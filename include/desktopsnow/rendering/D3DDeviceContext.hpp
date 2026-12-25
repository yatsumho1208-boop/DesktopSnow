#pragma once

#include "desktopsnow/core/ComPtr.hpp"

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <windows.h>

namespace desktopsnow {

// Shared hardware-accelerated Direct3D 11 + Direct2D 1.1 + DirectWrite + DirectComposition device.
class D3DDeviceContext {
public:
    D3DDeviceContext() = default;
    ~D3DDeviceContext();

    D3DDeviceContext(const D3DDeviceContext&) = delete;
    D3DDeviceContext& operator=(const D3DDeviceContext&) = delete;

    bool Initialize();
    void Shutdown();
    bool IsValid() const { return d3dDevice_ && d2dDevice_ && dcompDevice_; }

    ID3D11Device* D3DDevice() const { return d3dDevice_.Get(); }
    IDXGIDevice* DXGIDevice() const { return dxgiDevice_.Get(); }
    IDXGIFactory2* DXGIFactory() const { return dxgiFactory_.Get(); }
    ID2D1Factory1* D2DFactory() const { return d2dFactory_.Get(); }
    ID2D1Device* D2DDevice() const { return d2dDevice_.Get(); }
    IDWriteFactory* DWriteFactory() const { return dwriteFactory_.Get(); }
    IDCompositionDevice* DCompDevice() const { return dcompDevice_.Get(); }

private:
    HMODULE dcompModule_ = nullptr;
    ComPtr<ID3D11Device> d3dDevice_;
    ComPtr<ID3D11DeviceContext> d3dContext_;
    ComPtr<IDXGIDevice> dxgiDevice_;
    ComPtr<IDXGIFactory2> dxgiFactory_;
    ComPtr<ID2D1Factory1> d2dFactory_;
    ComPtr<ID2D1Device> d2dDevice_;
    ComPtr<IDWriteFactory> dwriteFactory_;
    ComPtr<IDCompositionDevice> dcompDevice_;
};

} // namespace desktopsnow
