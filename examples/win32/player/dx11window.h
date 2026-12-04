#pragma once
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <cstdio>
#include "win_utils.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")

using namespace NAMESPACE_RIME;

class DX11Window {
public:
    DX11Window() = default;
    ~DX11Window() { cleanup(); }

    bool init(const char* title, int width, int height) {
        // Create window
        HINSTANCE hInstance = GetModuleHandle(nullptr);
        WNDCLASSEXA wc = { sizeof(WNDCLASSEXA) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "DX11Window";
        RegisterClassExA(&wc);

        RECT rect = { 0, 0, width, height };
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

        DWORD dwExStyle = 0; // WS_EX_TOPMOST
        m_hwnd = CreateWindowExA(
            dwExStyle, "DX11Window", title,
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            200, 200, rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, hInstance, this
        );
        if (!m_hwnd) {
            return false;
        }

        SetWindowLongPtr(m_hwnd, GWLP_USERDATA, (LONG_PTR)(this));

        // Create ID3D11Device/ID3D11DeviceContext/SwapChain
        DXGI_SWAP_CHAIN_DESC sd = {};
        sd.BufferCount = 2;
        sd.BufferDesc.Width = width;
        sd.BufferDesc.Height = height;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferDesc.RefreshRate.Numerator = 60;
        sd.BufferDesc.RefreshRate.Denominator = 1;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = m_hwnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

        UINT createDeviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0 };
        HRESULT hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, createDeviceFlags,
            featureLevels, 1, D3D11_SDK_VERSION, &sd,
            &m_swapChain, &m_device, nullptr, &m_context
        );

        if (FAILED(hr)) return false;

        // Init D3D11 Video Processor (NV12 -> RGB)
        if (!initVideoProcessor(width, height)) {
            PLAYER_LOG("[D3D11] Failed to initialize Video Processor!\n");
            return false;
        }

        resizeBuffers(width, height);
        return true;
    }

    // Render video d3d11 texture (Zero-Copy)
    void renderFrame(const RmVideoFrame& video_frame) {
        if (video_frame.avframe() == nullptr
            || !video_frame.is_hw_d3d_frame()
            || !m_videoContext
            || !m_backBuffer) {
            return;
        }

        m_last_rendered_frame.release();
        m_last_rendered_frame = video_frame;
        redrawLastFrame();
    }

    void resize(int w, int h) {
        if (!m_hwnd) {
            return;
        }

        RECT rect = { 0, 0, w, h };
        DWORD style = (DWORD)GetWindowLongPtrA(m_hwnd, GWL_STYLE);
        DWORD exStyle = (DWORD)GetWindowLongPtrA(m_hwnd, GWL_EXSTYLE);
        AdjustWindowRectEx(&rect, style, FALSE, exStyle);

        SetWindowPos(m_hwnd, nullptr, 0, 0, rect.right - rect.left, rect.bottom - rect.top,
            SWP_NOZORDER | SWP_NOMOVE | SWP_NOACTIVATE);

        resizeBuffers(w, h);
    }

    void resizeBuffers(int w, int h) {
        if (!m_swapChain || w <= 0 || h <= 0) {
            return;
        }
        if (m_buffer_width == w && m_buffer_height == h) {
            return;
        }

        m_buffer_width = w;
        m_buffer_height = h;

        if (m_outputView) {
            m_outputView->Release();
            m_outputView = nullptr;
        }
        if (m_renderTargetView) {
            m_renderTargetView->Release();
            m_renderTargetView = nullptr;
        }
        if (m_backBuffer) {
            m_backBuffer->Release();
            m_backBuffer = nullptr;
        }

        // Resize buffer size of SwapChain
        HRESULT hr = m_swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
        if (SUCCEEDED(hr)) {
            createViews();
            redrawLastFrame();
        }
    }

    void playerDidClosed() {
        m_texture_cache.clear();
        m_last_rendered_frame.release();
    }

    ID3D11Device* getDevice() const { return m_device; }
    ID3D11DeviceContext* getContext() const { return m_context; }
    LUID getD3D11DeviceLUID() { return WinUtils::getD3D11DeviceLUID(m_device); };
    bool isD3D11Renderer() { return true; };

    HWND getHWND() const { return m_hwnd; }
    std::string winName() { return "DX11Window"; }
    void setText(const char* text = nullptr) {}
    void setWinTitle(const char* title) { ::SetWindowTextA(m_hwnd, title); }
    void setEventWatcher(std::function<int(HWND, UINT, WPARAM, LPARAM)> w) { m_eventWatcher = w; }

private:
    void redrawLastFrame() {
        if (m_last_rendered_frame.avframe() == nullptr
            || !m_last_rendered_frame.is_hw_d3d_frame()
            || !m_videoContext
            || !m_backBuffer
            || !m_outputView) {
            return;
        }

        ID3D11Texture2D* ffmpeg_hw_texture = m_last_rendered_frame.hw_d3d_texture();
        int texture_slice_index = m_last_rendered_frame.hw_texture_slice_index();
        if (!ffmpeg_hw_texture) {
            return;
        }

        int src_width = m_last_rendered_frame.width();
        int src_height = m_last_rendered_frame.height();
        if (src_width <= 0 || src_height <= 0) {
            src_width = m_buffer_width;
            src_height = m_buffer_height;
        }

        HANDLE shared_handle = WinUtils::getSharedHandleFromTexture(ffmpeg_hw_texture);
        ID3D11Texture2D* dev_texture = m_texture_cache.openSharedTexture(m_device, shared_handle);
        if (!dev_texture) {
            return;
        }

        D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC inputDesc = {};
        inputDesc.FourCC = 0;
        inputDesc.ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D;
        inputDesc.Texture2D.MipSlice = 0;
        inputDesc.Texture2D.ArraySlice = texture_slice_index;

        ID3D11VideoProcessorInputView* pInputView = nullptr;
        HRESULT hr = m_videoDevice->CreateVideoProcessorInputView(
            dev_texture, m_videoEnum, &inputDesc, &pInputView
        );

        if (SUCCEEDED(hr) && pInputView) {
            // Clear the background to black
            float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
            m_context->ClearRenderTargetView(m_renderTargetView, clearColor);

            // Setup stream rect and output rect
            RECT srcRect = { 0, 0, src_width, src_height };
            m_videoContext->VideoProcessorSetStreamSourceRect(m_videoProcessor, 0, TRUE, &srcRect);

            RECT destRect = calculateAspectFitRect(src_width, src_height, m_buffer_width, m_buffer_height);
            m_videoContext->VideoProcessorSetStreamDestRect(m_videoProcessor, 0, TRUE, &destRect);

            // Setup color space
            D3D11_VIDEO_PROCESSOR_COLOR_SPACE dynamicColorSpace = WinUtils::getFrameColorSpace(m_last_rendered_frame);
            m_videoContext->VideoProcessorSetStreamColorSpace(m_videoProcessor, 0, &dynamicColorSpace);
            m_videoContext->VideoProcessorSetOutputColorSpace(m_videoProcessor, &dynamicColorSpace);

            D3D11_VIDEO_PROCESSOR_STREAM stream = {};
            stream.Enable = TRUE;
            stream.pInputSurface = pInputView;

            // Draw
            m_videoContext->VideoProcessorBlt(m_videoProcessor, m_outputView, 0, 1, &stream);
            m_swapChain->Present(0, 0);
            pInputView->Release();
        }
    }

    RECT calculateAspectFitRect(int src_w, int src_h, int client_w, int client_h) {
        RECT rect = { 0, 0, client_w, client_h };
        if (src_w <= 0 || src_h <= 0 || client_w <= 0 || client_h <= 0) {
            return rect;
        }

        float src_aspect = (float)src_w / (float)src_h;
        float client_aspect = (float)client_w / (float)client_h;

        int target_w = client_w;
        int target_h = client_h;

        if (src_aspect > client_aspect) {
            target_h = (int)(client_w / src_aspect);
        } else {
            target_w = (int)(client_h * src_aspect);
        }

        int offset_x = (client_w - target_w) / 2;
        int offset_y = (client_h - target_h) / 2;

        rect.left = offset_x;
        rect.top = offset_y;
        rect.right = offset_x + target_w;
        rect.bottom = offset_y + target_h;

        return rect;
    }

    bool initVideoProcessor(int width, int height) {
        HRESULT hr = m_device->QueryInterface(__uuidof(ID3D11VideoDevice), (void**)&m_videoDevice);
        if (FAILED(hr)) {
            return false;
        }

        hr = m_context->QueryInterface(__uuidof(ID3D11VideoContext), (void**)&m_videoContext);
        if (FAILED(hr)) {
            return false;
        }

        D3D11_VIDEO_PROCESSOR_CONTENT_DESC contentDesc = {};
        contentDesc.InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE;
        contentDesc.InputWidth = width;
        contentDesc.InputHeight = height;
        contentDesc.OutputWidth = width;
        contentDesc.OutputHeight = height;
        contentDesc.Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL;

        hr = m_videoDevice->CreateVideoProcessorEnumerator(&contentDesc, &m_videoEnum);
        if (FAILED(hr)) {
            return false;
        }

        hr = m_videoDevice->CreateVideoProcessor(m_videoEnum, 0, &m_videoProcessor);
        return SUCCEEDED(hr);
    }

    bool createViews() {
        HRESULT hr = m_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&m_backBuffer);
        if (FAILED(hr)) {
            return false;
        }

        hr = m_device->CreateRenderTargetView(m_backBuffer, nullptr, &m_renderTargetView);
        if (FAILED(hr)) {
            return false;
        }

        D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC outputDesc = {};
        outputDesc.ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D;
        outputDesc.Texture2D.MipSlice = 0;

        hr = m_videoDevice->CreateVideoProcessorOutputView(m_backBuffer, m_videoEnum,
            &outputDesc, &m_outputView);

        return SUCCEEDED(hr);
    }

    void cleanup() {
        m_texture_cache.clear();

        if (m_renderTargetView) m_renderTargetView->Release();
        if (m_outputView) m_outputView->Release();
        if (m_backBuffer) m_backBuffer->Release();
        if (m_videoProcessor) m_videoProcessor->Release();
        if (m_videoEnum) m_videoEnum->Release();
        if (m_videoContext) m_videoContext->Release();
        if (m_videoDevice) m_videoDevice->Release();
        if (m_swapChain) m_swapChain->Release();
        if (m_context) m_context->Release();
        if (m_device) m_device->Release();
        if (m_hwnd) DestroyWindow(m_hwnd);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        DX11Window* win = (DX11Window*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
        if (win) {
            if (msg == WM_SIZE) {
                int w = LOWORD(lParam);
                int h = HIWORD(lParam);
                win->resizeBuffers(w, h);
            }
            if (win->m_eventWatcher
                && win->m_eventWatcher(hwnd, msg, wParam, lParam) == 0) {
                return 0;
            }
        }
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }

private:
    HWND m_hwnd = nullptr;
    int m_buffer_width = 0;
    int m_buffer_height = 0;

    ID3D11Device* m_device = nullptr;
    ID3D11DeviceContext* m_context = nullptr;
    IDXGISwapChain* m_swapChain = nullptr;

    ID3D11VideoDevice* m_videoDevice = nullptr;
    ID3D11VideoContext* m_videoContext = nullptr;
    ID3D11VideoProcessorEnumerator* m_videoEnum = nullptr;
    ID3D11VideoProcessor* m_videoProcessor = nullptr;
    ID3D11Texture2D* m_backBuffer = nullptr;
    ID3D11RenderTargetView* m_renderTargetView = nullptr;
    ID3D11VideoProcessorOutputView* m_outputView = nullptr;

    RmVideoFrame m_last_rendered_frame;
    SharedD3D11TextureCache m_texture_cache;
    std::function<int(HWND, UINT, WPARAM, LPARAM)> m_eventWatcher;
};