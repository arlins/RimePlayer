/*******************************************************************
  Created by: Arlin (arlins.dps@gmail.com) in RmPlayer project
  This file implements utility functions related to Windows.
 *******************************************************************/

#pragma once
#include "rm_foundation.h"

#ifdef RM_OS_WIN

#include <functional>
#include <type_traits>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>
#include "rm_types.h"

using Microsoft::WRL::ComPtr;

NAMESPACE_RIME_BEGIN

inline bool isValidLUID(LUID luid) {
    return (luid.LowPart != 0 || luid.HighPart != 0);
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

inline HANDLE getSharedHandleFromTexture(ID3D11Texture2D* d3d11_texture) {
    if (!d3d11_texture) {
        return nullptr;
    }

    IDXGIResource* dxgi_resource = nullptr;
    HANDLE shared_handle = nullptr;

    HRESULT hr = d3d11_texture->QueryInterface(__uuidof(IDXGIResource), (void**)&dxgi_resource);
    if (SUCCEEDED(hr) && dxgi_resource) {
        dxgi_resource->GetSharedHandle(&shared_handle);
        dxgi_resource->Release();
    }
    return shared_handle;
}

// Create a new D3D11 device on the corresponding graphics card 
// based on the specified LUID.
inline ID3D11Device* createD3D11Device(LUID target_luid) {
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory))) {
        return nullptr;
    }

    IDXGIAdapter* target_adapter = nullptr;
    IDXGIAdapter* adapter = nullptr;
    UINT index = 0;

    // Iterate through and precisely match LUIDs to locate the graphics adapter.
    while (factory->EnumAdapters(index, &adapter) != DXGI_ERROR_NOT_FOUND) {
        DXGI_ADAPTER_DESC desc{};
        adapter->GetDesc(&desc);
        if (desc.AdapterLuid.LowPart == target_luid.LowPart &&
            desc.AdapterLuid.HighPart == target_luid.HighPart) {
            target_adapter = adapter;
            break;
        }
        adapter->Release();
        adapter = nullptr;
        index++;
    }
    factory->Release();
    factory = nullptr;

    if (!target_adapter) {
        return nullptr;
    }

    // Create an independent D3D11 device on the target GPU
    ID3D11Device* local_device = nullptr;
    UINT createDeviceFlags = D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL outFeatureLevel;

    HRESULT hr = D3D11CreateDevice(
        target_adapter,  
        D3D_DRIVER_TYPE_UNKNOWN,
        nullptr,
        createDeviceFlags,
        featureLevels,
        1,
        D3D11_SDK_VERSION,
        &local_device, 
        &outFeatureLevel,
        nullptr
    );

    target_adapter->Release();
    target_adapter = nullptr;

    if (FAILED(hr) || !local_device) {
        return nullptr;
    }

    return local_device;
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
        pMultiThread->SetMultithreadProtected(enable?TRUE:FALSE);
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

NAMESPACE_RIME_END

#endif // RM_OS_WIN