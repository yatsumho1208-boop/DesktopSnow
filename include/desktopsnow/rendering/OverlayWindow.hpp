#pragma once

#include "desktopsnow/core/ComPtr.hpp"
#include "desktopsnow/core/Types.hpp"

#include <d2d1_1.h>
#include <dcomp.h>
#include <dxgi1_2.h>
#include <functional>
#include <windows.h>

namespace desktopsnow {

class D3DDeviceContext;

struct OverlayMouseCallbacks {
    std::function<void(Vec2, bool)> onLeftDown;
    std::function<void(Vec2)> onRightDown;
    std::function<void(Vec2)> onMouseMove;
    std::function<void(Vec2)> onLeftUp;
    std::function<void(Vec2)> onRightUp;
    std::function<void()> onCancel;
};

// Transparent, borderless, click-through per-monitor DirectComposition overlay window.
class OverlayWindow {
public:
    OverlayWindow() = default;
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    static bool RegisterWindowClass(HINSTANCE hInstance);

    bool Create(HINSTANCE hInstance, const MonitorInfo& monitor, D3DDeviceContext& device);
    void Destroy();

    bool Resize(const MonitorInfo& monitor, D3DDeviceContext& device);

    void SetClickThrough(bool clickThrough);
    bool IsClickThrough() const { return clickThrough_; }

    void SetVisible(bool visible);
    bool IsVisible() const { return visible_; }

    void SetCallbacks(OverlayMouseCallbacks cb) { callbacks_ = std::move(cb); }

    void BeginExternalCapture();
    void EndExternalCapture();

    bool BeginFrame();
    HRESULT EndFrameAndPresent(bool sync = false);

    ID2D1DeviceContext* D2DContext() const { return d2dContext_.Get(); }
    HWND Hwnd() const { return hwnd_; }
    const MonitorInfo& Monitor() const { return monitor_; }

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    bool CreateSwapChainResources(D3DDeviceContext& device);
    void ReleaseSwapChainResources();

    HWND hwnd_ = nullptr;
    MonitorInfo monitor_{};
    D3DDeviceContext* device_ = nullptr;

    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID2D1DeviceContext> d2dContext_;
    ComPtr<ID2D1Bitmap1> targetBitmap_;
    ComPtr<IDCompositionTarget> dcompTarget_;
    ComPtr<IDCompositionVisual> dcompVisual_;

    OverlayMouseCallbacks callbacks_;
    bool clickThrough_ = true;
    bool visible_ = true;
    bool capturing_ = false;
};

} // namespace desktopsnow
