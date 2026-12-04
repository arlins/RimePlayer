#pragma once
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <cstdio>
#include <unordered_map>
#include "win_utils.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "d3dcompiler.lib")

using namespace NAMESPACE_RIME;

class DX11Window2 {
    struct Vertex {
        float x, y, z;
        float u, v;
    };

    struct TextureSliceSRV {
        ID3D11ShaderResourceView* srv_y;
        ID3D11ShaderResourceView* srv_uv;
    };

public:
    DX11Window2() = default;
    ~DX11Window2() { cleanup(); }
    std::string winName() { return "DX11Window2"; }

    bool init(const char* title, int width, int height) {
        // Create window
        HINSTANCE hInstance = GetModuleHandle(nullptr);
        WNDCLASSEXA wc = { sizeof(WNDCLASSEXA) };
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = WndProc;
        wc.hInstance = hInstance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = "DX11Window2";
        RegisterClassExA(&wc);

        RECT rect = { 0, 0, width, height };
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

        DWORD dwExStyle = 0;
        m_hwnd = CreateWindowExA(
            dwExStyle, "DX11Window2", title,
            WS_OVERLAPPEDWINDOW | WS_VISIBLE,
            200, 200, rect.right - rect.left, rect.bottom - rect.top,
            nullptr, nullptr, hInstance, this
        );
        if (!m_hwnd) {
            return false;
        }

        SetWindowLongPtr(m_hwnd, GWLP_USERDATA, (LONG_PTR)(this));

        // Create ID3D11Device/ID3D11DeviceContext/SwapChainn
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

        if (FAILED(hr)) {
            return false;
        }

        // Init pipeline (HLSL, VS/PS, Sampler)
        if (!initShaderPipeline()) {
            PLAYER_LOG("[D3D11] Failed to initialize shader pipeline.\n");
            return false;
        }

        // Resize buffer
        resizeBuffers(width, height);
        return true;
    }

    // Render video d3d11 texture (Zero-Copy)
    void renderFrame(const RmVideoFrame& video_frame) {
        if (video_frame.avframe() == nullptr || !video_frame.is_hw_d3d_frame() || !m_renderTargetView) {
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

        if (m_renderTargetView) {
            m_renderTargetView->Release();
            m_renderTargetView = nullptr;
        }

        HRESULT hr = m_swapChain->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0);
        if (SUCCEEDED(hr)) {
            createRenderTarget();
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

    void setText(const char* text = nullptr) {}
    void setWinTitle(const char* title) { ::SetWindowTextA(m_hwnd, title); }
    HWND getHWND() const { return m_hwnd; }
    void setEventWatcher(std::function<int(HWND, UINT, WPARAM, LPARAM)> w) { m_eventWatcher = w; }

private:
    void redrawLastFrame() {
        if (m_last_rendered_frame.avframe() == nullptr
            || !m_last_rendered_frame.is_hw_d3d_frame()
            || !m_renderTargetView) {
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

        // Obtain a shared handle and open shared texture
        HANDLE shared_handle = WinUtils::getSharedHandleFromTexture(ffmpeg_hw_texture);
        ID3D11Texture2D* dev_texture = m_texture_cache.openSharedTexture(m_device, shared_handle);
        if (!dev_texture) {
            return;
        }

        // Retrieve/Create Y/UV Shader Resource View (SRV) for this texture slice.
        ID3D11ShaderResourceView* srv_y = nullptr;
        ID3D11ShaderResourceView* srv_uv = nullptr;
        if (!getOrCreateSRVs(dev_texture, texture_slice_index, src_width, src_height, &srv_y, &srv_uv)) {
            return;
        }

        // Clear the screen and fill it with black.
        float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        m_context->ClearRenderTargetView(m_renderTargetView, clearColor);

        // Calculate a proportionally scaled viewport
        D3D11_VIEWPORT viewport = calculateAspectFitViewport(src_width, src_height, m_buffer_width, m_buffer_height);
        m_context->RSSetViewports(1, &viewport);

        // Setup render pipeline state
        m_context->OMSetRenderTargets(1, &m_renderTargetView, nullptr);

        UINT stride = sizeof(Vertex);
        UINT offset = 0;
        m_context->IASetVertexBuffers(0, 1, &m_vertexBuffer, &stride, &offset);
        m_context->IASetInputLayout(m_inputLayout);
        m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);

        m_context->VSSetShader(m_vertexShader, nullptr, 0);
        m_context->PSSetShader(m_pixelShader, nullptr, 0);
        m_context->PSSetSamplers(0, 1, &m_samplerState);

        // Bind SRVs for hardware-decoded texture slices (t0: Y, t1: UV)
        ID3D11ShaderResourceView* srvs[2] = { srv_y, srv_uv };
        m_context->PSSetShaderResources(0, 2, srvs);

        // Draw
        m_context->Draw(4, 0);
        m_swapChain->Present(0, 0);

        // Unbind SRV
        ID3D11ShaderResourceView* nullSRVs[2] = { nullptr, nullptr };
        m_context->PSSetShaderResources(0, 2, nullSRVs);
    }

    // Obtain/create the Y and UV SRVs corresponding to the texture slice
    bool getOrCreateSRVs(ID3D11Texture2D* texture, int slice_index, int width, int height,
        ID3D11ShaderResourceView** out_srv_y, ID3D11ShaderResourceView** out_srv_uv) {

        auto it = m_srv_cache.find(texture);
        if (it != m_srv_cache.end()) {
            auto& slice_map = it->second;
            auto slice_it = slice_map.find(slice_index);
            if (slice_it != slice_map.end()) {
                *out_srv_y = slice_it->second.srv_y;
                *out_srv_uv = slice_it->second.srv_uv;
                return true; // Hits cache
            }
        }

        // No cache, create dedicated Y and UV views for this Texture2D Array slice.
        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = DXGI_FORMAT_R8_UNORM;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        srvDesc.Texture2DArray.MostDetailedMip = 0;
        srvDesc.Texture2DArray.MipLevels = 1;
        srvDesc.Texture2DArray.FirstArraySlice = slice_index;
        srvDesc.Texture2DArray.ArraySize = 1;

        ID3D11ShaderResourceView* srv_y = nullptr;
        HRESULT hr = m_device->CreateShaderResourceView(texture, &srvDesc, &srv_y);
        if (FAILED(hr)) return false;

        srvDesc.Format = DXGI_FORMAT_R8G8_UNORM; // UV plane
        ID3D11ShaderResourceView* srv_uv = nullptr;
        hr = m_device->CreateShaderResourceView(texture, &srvDesc, &srv_uv);
        if (FAILED(hr)) {
            srv_y->Release();
            return false;
        }

        TextureSliceSRV cached_srvs = { srv_y, srv_uv };
        m_srv_cache[texture][slice_index] = cached_srvs;

        *out_srv_y = srv_y;
        *out_srv_uv = srv_uv;
        return true;
    }

    D3D11_VIEWPORT calculateAspectFitViewport(int src_w, int src_h, int client_w, int client_h) {
        D3D11_VIEWPORT vp = {};
        vp.MinDepth = 0.0f;
        vp.MaxDepth = 1.0f;

        if (src_w <= 0 || src_h <= 0 || client_w <= 0 || client_h <= 0) {
            vp.Width = (FLOAT)client_w;
            vp.Height = (FLOAT)client_h;
            vp.TopLeftX = 0.0f;
            vp.TopLeftY = 0.0f;
            return vp;
        }

        float src_aspect = (float)src_w / (float)src_h;
        float client_aspect = (float)client_w / (float)client_h;

        float target_w = (float)client_w;
        float target_h = (float)client_h;

        if (src_aspect > client_aspect) {
            target_h = client_w / src_aspect;
        } else {
            target_w = client_h * src_aspect;
        }

        vp.Width = target_w;
        vp.Height = target_h;
        vp.TopLeftX = (client_w - target_w) / 2.0f;
        vp.TopLeftY = (client_h - target_h) / 2.0f;

        return vp;
    }

    bool createRenderTarget() {
        ID3D11Texture2D* pBackBuffer = nullptr;
        HRESULT hr = m_swapChain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void**)&pBackBuffer);
        if (FAILED(hr)) {
            return false;
        }

        hr = m_device->CreateRenderTargetView(pBackBuffer, nullptr, &m_renderTargetView);
        pBackBuffer->Release();
        return SUCCEEDED(hr);
    }

    bool initShaderPipeline() {
        const char* hlslSource = R"(
            Texture2DArray g_TextureY  : register(t0);
            Texture2DArray g_TextureUV : register(t1);
            SamplerState g_Sampler : register(s0);

            struct VS_INPUT {
                float3 pos : POSITION;
                float2 tex : TEXCOORD;
            };

            struct PS_INPUT {
                float4 pos : SV_POSITION;
                float2 tex : TEXCOORD;
            };

            PS_INPUT VS(VS_INPUT input) {
                PS_INPUT output;
                output.pos = float4(input.pos, 1.0f);
                output.tex = input.tex;
                return output;
            }

            float4 PS(PS_INPUT input) : SV_Target {
                // Since it is a Texture2DArray, pass 0 as the slice index for the third parameter.
                float y = g_TextureY.Sample(g_Sampler, float3(input.tex, 0.0f)).r;
                float2 uv = g_TextureUV.Sample(g_Sampler, float3(input.tex, 0.0f)).rg;
                
                // Convert Limited Range (16–235) to Full Range (0–255), 
                // and use the BT.709 matrix
                y = (y - 0.062745f) * 1.164383f;
                float u = uv.x - 0.5f;
                float v = uv.y - 0.5f;

                float r = y + 1.792741f * v;
                float g = y - 0.213248f * u - 0.532909f * v;
                float b = y + 2.112402f * u;

                return float4(saturate(r), saturate(g), saturate(b), 1.0f);
            }
        )";

        ID3DBlob* vsBlob = nullptr;
        ID3DBlob* psBlob = nullptr;
        ID3DBlob* errorBlob = nullptr;

        HRESULT hr = D3DCompile(hlslSource, strlen(hlslSource), nullptr, nullptr, nullptr, "VS", "vs_5_0", 0, 0, &vsBlob, &errorBlob);
        if (FAILED(hr)) {
            if (errorBlob) { PLAYER_LOG("[Shader Error] VS: %s\n", (char*)errorBlob->GetBufferPointer()); errorBlob->Release(); }
            return false;
        }

        hr = D3DCompile(hlslSource, strlen(hlslSource), nullptr, nullptr, nullptr, "PS", "ps_5_0", 0, 0, &psBlob, &errorBlob);
        if (FAILED(hr)) {
            if (errorBlob) { PLAYER_LOG("[Shader Error] PS: %s\n", (char*)errorBlob->GetBufferPointer()); errorBlob->Release(); }
            if (vsBlob) vsBlob->Release();
            return false;
        }

        m_device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &m_vertexShader);
        m_device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &m_pixelShader);

        D3D11_INPUT_ELEMENT_DESC layoutDesc[] = {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        };
        m_device->CreateInputLayout(layoutDesc, 2, vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), &m_inputLayout);

        vsBlob->Release();
        psBlob->Release();

        Vertex vertices[] = {
            { -1.0f,  1.0f, 0.0f,  0.0f, 0.0f },
            {  1.0f,  1.0f, 0.0f,  1.0f, 0.0f },
            { -1.0f, -1.0f, 0.0f,  0.0f, 1.0f },
            {  1.0f, -1.0f, 0.0f,  1.0f, 1.0f },
        };

        D3D11_BUFFER_DESC bufferDesc = {};
        bufferDesc.Usage = D3D11_USAGE_DEFAULT;
        bufferDesc.ByteWidth = sizeof(vertices);
        bufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

        D3D11_SUBRESOURCE_DATA initData = {};
        initData.pSysMem = vertices;
        m_device->CreateBuffer(&bufferDesc, &initData, &m_vertexBuffer);

        D3D11_SAMPLER_DESC samplerDesc = {};
        samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
        samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        m_device->CreateSamplerState(&samplerDesc, &m_samplerState);

        return true;
    }

    void cleanup() {
        m_texture_cache.clear();
        for (auto& pair : m_srv_cache) {
            for (auto& slice_pair : pair.second) {
                if (slice_pair.second.srv_y) slice_pair.second.srv_y->Release();
                if (slice_pair.second.srv_uv) slice_pair.second.srv_uv->Release();
            }
        }
        m_srv_cache.clear();

        if (m_samplerState) m_samplerState->Release();
        if (m_vertexBuffer) m_vertexBuffer->Release();
        if (m_inputLayout) m_inputLayout->Release();
        if (m_pixelShader) m_pixelShader->Release();
        if (m_vertexShader) m_vertexShader->Release();
        if (m_renderTargetView) m_renderTargetView->Release();
        if (m_swapChain) m_swapChain->Release();
        if (m_context) m_context->Release();
        if (m_device) m_device->Release();
        if (m_hwnd) DestroyWindow(m_hwnd);
    }

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        DX11Window2* win = (DX11Window2*)GetWindowLongPtr(hwnd, GWLP_USERDATA);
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
    ID3D11RenderTargetView* m_renderTargetView = nullptr;

    ID3D11VertexShader* m_vertexShader = nullptr;
    ID3D11PixelShader* m_pixelShader = nullptr;
    ID3D11InputLayout* m_inputLayout = nullptr;
    ID3D11Buffer* m_vertexBuffer = nullptr;
    ID3D11SamplerState* m_samplerState = nullptr;

    RmVideoFrame m_last_rendered_frame;
    SharedD3D11TextureCache m_texture_cache;
    std::unordered_map<ID3D11Texture2D*, std::unordered_map<int, TextureSliceSRV>> m_srv_cache;
    std::function<int(HWND, UINT, WPARAM, LPARAM)> m_eventWatcher;
};