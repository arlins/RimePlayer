#pragma once
#include <unordered_map>
#include <mutex>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include "rimeplayer/rm_player.h"

using Microsoft::WRL::ComPtr;

#define PLAYER_LOG(...) rime::console_log_args("[PLAYER] " __VA_ARGS__)

class SharedD3D11TextureCache {
public:
    ~SharedD3D11TextureCache() {
        clear();
    }

    // Get or open a shared texture
    ID3D11Texture2D* openSharedTexture(ID3D11Device* device, HANDLE shared_handle) {
        if (!device || !shared_handle) {
            return nullptr;
        }

        auto it = m_texture_cache.find(shared_handle);
        if (it != m_texture_cache.end()) {
            if (it->second) {
                return it->second; // Hits cache
            }
        }

        // Cache missed, open shared resource 
        ID3D11Texture2D* tex = nullptr;
        HRESULT hr = device->OpenSharedResource(shared_handle, __uuidof(ID3D11Texture2D),
            reinterpret_cast<void**>(&tex));

        if (SUCCEEDED(hr) && tex) {
            m_texture_cache[shared_handle] = tex;
            return tex;
        }

        return nullptr;
    }

    void clear() {
        for (auto& pair : m_texture_cache) {
            if (pair.second) {
                pair.second->Release();
            }
        }
        m_texture_cache.clear();
    }

    size_t size() {
        return m_texture_cache.size();
    }

private:
    std::unordered_map<HANDLE, ID3D11Texture2D*> m_texture_cache;
};

// WinUtils
namespace WinUtils {
using namespace NAMESPACE_RIME;

static bool createD3DDevice(ID3D11Device*& device, ID3D11DeviceContext*& context) {
    UINT createDeviceFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL outFeatureLevel;
    HRESULT hr;

    hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        createDeviceFlags,
        featureLevels,
        1,
        D3D11_SDK_VERSION,
        &device,
        &outFeatureLevel,
        &context
    );

    return SUCCEEDED(hr);
}

inline bool createSwapChain(ID3D11Device* device, HWND hwnd, UINT width, 
    UINT height, IDXGISwapChain*& swapChain) {
    if (device == nullptr || !IsWindow(hwnd) || width == 0 || height == 0) {
        return false;
    }

    HRESULT hr;

    IDXGIDevice* dxgiDevice = nullptr;
    hr = device->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice);
    if (FAILED(hr))
        return false;

    IDXGIAdapter* dxgiAdapter = nullptr;
    hr = dxgiDevice->GetAdapter(&dxgiAdapter);
    dxgiDevice->Release();
    if (FAILED(hr)) {
        return false;
    }

    IDXGIFactory* dxgiFactory = nullptr;
    hr = dxgiAdapter->GetParent(__uuidof(IDXGIFactory), (void**)&dxgiFactory);
    dxgiAdapter->Release();
    if (FAILED(hr)) {
        return false;
    }

    DXGI_SWAP_CHAIN_DESC sd = {};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = width;
    sd.BufferDesc.Height = height;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

    hr = dxgiFactory->CreateSwapChain(device, &sd, &swapChain);
    dxgiFactory->Release();

    return SUCCEEDED(hr);
}

inline HANDLE getSharedHandleFromTexture(ID3D11Texture2D* d3d11_texture) {
    if (!d3d11_texture) {
        return nullptr;
    }

    IDXGIResource* dxgi_resource = nullptr;
    HANDLE shared_handle = nullptr;

    HRESULT hr = d3d11_texture->QueryInterface(__uuidof(IDXGIResource), (void**)&dxgi_resource);
    if (SUCCEEDED(hr) && dxgi_resource) {
        hr = dxgi_resource->GetSharedHandle(&shared_handle);
        dxgi_resource->Release();

        if (!SUCCEEDED(hr)) {
            shared_handle = nullptr;
        }
    }

    return shared_handle;
}

inline LUID getD3D11DeviceLUID(ID3D11Device* device) {
    LUID luid = { 0, 0 };
    if (!device) {
        return luid;
    }

    IDXGIDevice* dxgi_device = nullptr;
    if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgi_device))) {
        IDXGIAdapter* adapter = nullptr;
        if (SUCCEEDED(dxgi_device->GetAdapter(&adapter))) {
            DXGI_ADAPTER_DESC desc{};
            adapter->GetDesc(&desc);
            luid = desc.AdapterLuid;
            adapter->Release();
        }
        dxgi_device->Release();
    }

    return luid;
}

inline ComPtr<ID3D11DeviceContext> getImmediateDeviceContext(ID3D11Device* device) {
    if (!device) {
        return nullptr;
    }

    ComPtr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.GetAddressOf()); // AddRef
    return context;
}

inline bool enbaleMultithreadProtected(ID3D11DeviceContext* deviceContext, bool enable) {
    if (deviceContext == nullptr) {
        return false;
    }

    ID3D10Multithread* pMultiThread = nullptr;
    if (SUCCEEDED(deviceContext->QueryInterface(__uuidof(ID3D10Multithread), (void**)&pMultiThread))) {
        pMultiThread->SetMultithreadProtected(enable ? TRUE : FALSE);
        pMultiThread->Release();
        return true;
    }

    return false;
}

inline bool enbaleMultithreadProtected(ID3D11Device* device, bool enable) {
    auto deviceContext = getImmediateDeviceContext(device);
    if (!deviceContext) {
        return false;
    }

    return enbaleMultithreadProtected(deviceContext.Get(), enable);
}

inline D3D11_VIDEO_PROCESSOR_COLOR_SPACE getFrameColorSpace(const RmVideoFrame& frame) {
    D3D11_VIDEO_PROCESSOR_COLOR_SPACE colorSpace = {};

    // Usage: 0 = Playback, 1 = Video Processing
    colorSpace.Usage = 0;

    // Output RGB_Range: 0 = Full Range (0-255), 1 = Limited Range (16-235)
    colorSpace.RGB_Range = 0;

    // Input Nominal_Range: 
    // AVCOL_RANGE_JPEG (1) = Full Range (0-255)
    // AVCOL_RANGE_MPEG (2) = Limited Range (16-235)
    // 1 = Studio/Limited Range，2 = Full Range
    bool is_full_range = (frame.color_range() == AVCOL_RANGE_JPEG);
    colorSpace.Nominal_Range = is_full_range ? 2 : 1;

    // Init transformation matrix base on Color Space
    // YCbCr_Matrix: 0 = BT.601 (Standard), 1 = BT.709 (HD 1080p/720p)
    // AVCOL_SPC_BT709 (1), AVCOL_SPC_BT470BG / BT601 (5/6), AVCOL_SPC_BT2020_NC (9)
    int spc = frame.colorspace();
    if (spc == AVCOL_SPC_BT709) {
        colorSpace.YCbCr_Matrix = 1; // BT.709 (HD)
    } else if (spc == AVCOL_SPC_BT470BG || spc == AVCOL_SPC_SMPTE170M) {
        colorSpace.YCbCr_Matrix = 0; // BT.601 (Standard)
    } else {
        colorSpace.YCbCr_Matrix = (frame.height() > 720) ? 1 : 0;
    }

    // YCbCr_xvYCC
    // 0 = Standard color gamut, 1 = Extended color gamut (xvYCC)
    colorSpace.YCbCr_xvYCC = 0;

    return colorSpace;
}

}; // namespace WinUtils