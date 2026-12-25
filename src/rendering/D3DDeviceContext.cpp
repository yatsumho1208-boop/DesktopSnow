#include "desktopsnow/rendering/D3DDeviceContext.hpp"
#include "desktopsnow/core/Logger.hpp"

#include <cstdio>

namespace desktopsnow {

namespace {
using DCompositionCreateDeviceFn = HRESULT(WINAPI*)(IDXGIDevice*, REFIID, void**);
} // namespace

D3DDeviceContext::~D3DDeviceContext() {
    Shutdown();
}

bool D3DDeviceContext::Initialize() {
    Shutdown();

    D2D1_FACTORY_OPTIONS d2dOpts{};
    HRESULT hr = D2D1CreateFactory(
        D2D1_FACTORY_TYPE_SINGLE_THREADED,
        __uuidof(ID2D1Factory1),
        &d2dOpts,
        reinterpret_cast<void**>(d2dFactory_.ReleaseAndGetAddressOf()));
    if (FAILED(hr)) {
        LogError("D2D1CreateFactory failed.");
        return false;
    }

    hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(dwriteFactory_.ReleaseAndGetAddressOf()));
    if (FAILED(hr)) {
        LogError("DWriteCreateFactory failed.");
        return false;
    }

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0
    };

    hr = D3D11CreateDevice(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        levels,
        static_cast<UINT>(std::size(levels)),
        D3D11_SDK_VERSION,
        d3dDevice_.ReleaseAndGetAddressOf(),
        nullptr,
        d3dContext_.ReleaseAndGetAddressOf());

    if (FAILED(hr)) {
        LogWarn("Hardware D3D11CreateDevice failed, trying WARP fallback.");
        hr = D3D11CreateDevice(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            flags,
            levels,
            static_cast<UINT>(std::size(levels)),
            D3D11_SDK_VERSION,
            d3dDevice_.ReleaseAndGetAddressOf(),
            nullptr,
            d3dContext_.ReleaseAndGetAddressOf());
        if (FAILED(hr)) {
            LogError("D3D11CreateDevice failed for both Hardware and WARP.");
            return false;
        }
    }

    hr = d3dDevice_.As(&dxgiDevice_);
    if (FAILED(hr)) {
        LogError("QueryInterface IDXGIDevice failed.");
        return false;
    }

    ComPtr<IDXGIAdapter> adapter;
    hr = dxgiDevice_->GetAdapter(adapter.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        LogError("IDXGIDevice::GetAdapter failed.");
        return false;
    }

    hr = adapter->GetParent(__uuidof(IDXGIFactory2), reinterpret_cast<void**>(dxgiFactory_.ReleaseAndGetAddressOf()));
    if (FAILED(hr)) {
        LogError("IDXGIAdapter::GetParent(IDXGIFactory2) failed.");
        return false;
    }

    hr = d2dFactory_->CreateDevice(dxgiDevice_.Get(), d2dDevice_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        LogError("ID2D1Factory1::CreateDevice failed.");
        return false;
    }

    // Dynamically load DCompositionCreateDevice from dcomp.dll for MSVC + MinGW portability
    dcompModule_ = LoadLibraryW(L"dcomp.dll");
    if (!dcompModule_) {
        LogError("Failed to load dcomp.dll.");
        return false;
    }

    auto createDComp = reinterpret_cast<DCompositionCreateDeviceFn>(
        GetProcAddress(dcompModule_, "DCompositionCreateDevice"));
    if (!createDComp) {
        LogError("GetProcAddress(DCompositionCreateDevice) failed.");
        return false;
    }

    hr = createDComp(
        dxgiDevice_.Get(),
        __uuidof(IDCompositionDevice),
        reinterpret_cast<void**>(dcompDevice_.ReleaseAndGetAddressOf()));
    if (FAILED(hr)) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "DCompositionCreateDevice failed: 0x%08lX", static_cast<unsigned long>(hr));
        LogError(buf);
        return false;
    }

    LogInfo("D3D11 + Direct2D 1.1 + DirectWrite + DirectComposition initialized.");
    return true;
}

void D3DDeviceContext::Shutdown() {
    dcompDevice_.Reset();
    d2dDevice_.Reset();
    d2dFactory_.Reset();
    dwriteFactory_.Reset();
    dxgiFactory_.Reset();
    dxgiDevice_.Reset();
    d3dContext_.Reset();
    d3dDevice_.Reset();
    if (dcompModule_) {
        FreeLibrary(dcompModule_);
        dcompModule_ = nullptr;
    }
}

} // namespace desktopsnow
