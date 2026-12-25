#include "desktopsnow/rendering/OverlayWindow.hpp"
#include "desktopsnow/core/Logger.hpp"
#include "desktopsnow/rendering/D3DDeviceContext.hpp"

#include <cstdio>
#include <windowsx.h>

namespace desktopsnow {

namespace {
constexpr const wchar_t* kOverlayClassName = L"DesktopSnow_OverlayWindowClass";

LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    OverlayWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<OverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
} // namespace

OverlayWindow::~OverlayWindow() {
    Destroy();
}

bool OverlayWindow::RegisterWindowClass(HINSTANCE hInstance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = OverlayWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kOverlayClassName;

    ATOM atom = RegisterClassExW(&wc);
    return atom != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

bool OverlayWindow::Create(HINSTANCE hInstance, const MonitorInfo& monitor, D3DDeviceContext& device) {
    Destroy();
    monitor_ = monitor;
    device_ = &device;

    // WS_EX_LAYERED + WS_EX_TRANSPARENT is required for true cross-process OS click-through
    // on Windows 10/11 (combined with WS_EX_NOREDIRECTIONBITMAP for zero GDI bitmap overhead).
    DWORD exStyle = WS_EX_TOPMOST |
                    WS_EX_TOOLWINDOW |
                    WS_EX_NOACTIVATE |
                    WS_EX_LAYERED |
                    WS_EX_TRANSPARENT |
                    WS_EX_NOREDIRECTIONBITMAP;

    const int winH = std::max(1, monitor.Height() - 1);

    hwnd_ = CreateWindowExW(
        exStyle,
        kOverlayClassName,
        L"DesktopSnow Overlay",
        WS_POPUP,
        monitor.bounds.left,
        monitor.bounds.top,
        monitor.Width(),
        winH,
        nullptr,
        nullptr,
        hInstance,
        this);

    if (!hwnd_) {
        LogError("CreateWindowExW failed for OverlayWindow.");
        return false;
    }

    clickThrough_ = true;
    visible_ = true;

    if (!CreateSwapChainResources(device)) {
        Destroy();
        return false;
    }

    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    return true;
}

void OverlayWindow::Destroy() {
    ReleaseSwapChainResources();
    if (hwnd_) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    device_ = nullptr;
}

bool OverlayWindow::CreateSwapChainResources(D3DDeviceContext& device) {
    ReleaseSwapChainResources();
    if (!hwnd_ || !device.IsValid()) return false;

    const UINT w = static_cast<UINT>(std::max(1, monitor_.Width()));
    const UINT h = static_cast<UINT>(std::max(1, monitor_.Height() - 1));

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = w;
    desc.Height = h;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.Stereo = FALSE;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    desc.Flags = 0;

    HRESULT hr = device.DXGIFactory()->CreateSwapChainForComposition(
        device.DXGIDevice(),
        &desc,
        nullptr,
        swapChain_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "CreateSwapChainForComposition failed: 0x%08lX", static_cast<unsigned long>(hr));
        LogError(buf);
        return false;
    }

    hr = device.D2DDevice()->CreateDeviceContext(
        D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
        d2dContext_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        LogError("CreateDeviceContext failed.");
        return false;
    }

    ComPtr<IDXGISurface> backBuffer;
    hr = swapChain_->GetBuffer(0, __uuidof(IDXGISurface), reinterpret_cast<void**>(backBuffer.ReleaseAndGetAddressOf()));
    if (FAILED(hr)) {
        LogError("SwapChain::GetBuffer failed.");
        return false;
    }

    D2D1_BITMAP_PROPERTIES1 bmpProps = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.0f, 96.0f);

    hr = d2dContext_->CreateBitmapFromDxgiSurface(
        backBuffer.Get(),
        &bmpProps,
        targetBitmap_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        LogError("CreateBitmapFromDxgiSurface failed.");
        return false;
    }

    d2dContext_->SetTarget(targetBitmap_.Get());
    d2dContext_->SetDpi(96.0f, 96.0f);
    d2dContext_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    hr = device.DCompDevice()->CreateTargetForHwnd(hwnd_, TRUE, dcompTarget_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        LogError("DComp::CreateTargetForHwnd failed.");
        return false;
    }

    hr = device.DCompDevice()->CreateVisual(dcompVisual_.ReleaseAndGetAddressOf());
    if (FAILED(hr)) {
        LogError("DComp::CreateVisual failed.");
        return false;
    }

    hr = dcompVisual_->SetContent(swapChain_.Get());
    if (FAILED(hr)) {
        LogError("DCompVisual::SetContent failed.");
        return false;
    }

    hr = dcompTarget_->SetRoot(dcompVisual_.Get());
    if (FAILED(hr)) {
        LogError("DCompTarget::SetRoot failed.");
        return false;
    }

    hr = device.DCompDevice()->Commit();
    if (FAILED(hr)) {
        LogError("DComp::Commit failed.");
        return false;
    }

    return true;
}

void OverlayWindow::ReleaseSwapChainResources() {
    if (d2dContext_) {
        d2dContext_->SetTarget(nullptr);
    }
    targetBitmap_.Reset();
    d2dContext_.Reset();
    dcompVisual_.Reset();
    dcompTarget_.Reset();
    swapChain_.Reset();
}

bool OverlayWindow::Resize(const MonitorInfo& monitor, D3DDeviceContext& device) {
    monitor_ = monitor;
    if (!hwnd_) return false;

    SetWindowPos(
        hwnd_,
        HWND_TOPMOST,
        monitor.bounds.left,
        monitor.bounds.top,
        monitor.Width(),
        std::max(1, monitor.Height() - 1),
        SWP_NOACTIVATE | (visible_ ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));

    return CreateSwapChainResources(device);
}

void OverlayWindow::SetClickThrough(bool clickThrough) {
    if (!hwnd_ || clickThrough_ == clickThrough) return;
    clickThrough_ = clickThrough;

    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    if (clickThrough) {
        ex |= (WS_EX_LAYERED | WS_EX_TRANSPARENT);
    } else {
        ex &= ~(WS_EX_LAYERED | WS_EX_TRANSPARENT);
    }
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void OverlayWindow::SetVisible(bool visible) {
    if (!hwnd_ || visible_ == visible) return;
    visible_ = visible;

    if (!visible) {
        if (capturing_) {
            ReleaseCapture();
            capturing_ = false;
        }
        SetClickThrough(true);
        ShowWindow(hwnd_, SW_HIDE);
    } else {
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

void OverlayWindow::BeginExternalCapture() {
    if (!hwnd_) return;
    SetClickThrough(false);
    SetCapture(hwnd_);
    capturing_ = true;
}

void OverlayWindow::EndExternalCapture() {
    if (!hwnd_) return;
    if (capturing_) {
        capturing_ = false;
        ReleaseCapture();
    }
    SetClickThrough(true);
}

bool OverlayWindow::BeginFrame() {
    if (!d2dContext_ || !visible_) return false;
    d2dContext_->BeginDraw();
    d2dContext_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    return true;
}

HRESULT OverlayWindow::EndFrameAndPresent(bool sync) {
    if (!d2dContext_ || !swapChain_) return E_FAIL;
    HRESULT hr = d2dContext_->EndDraw();
    if (FAILED(hr)) return hr;
    return swapChain_->Present(sync ? 1 : 0, 0);
}

LRESULT OverlayWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        case WM_NCHITTEST:
            return clickThrough_ ? HTTRANSPARENT : HTCLIENT;

        case WM_SETCURSOR:
            if (!clickThrough_) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;

        case WM_LBUTTONDOWN: {
            Vec2 pt{static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam))};
            bool shift = (wParam & MK_SHIFT) != 0;
            SetCapture(hwnd_);
            capturing_ = true;
            if (callbacks_.onLeftDown) callbacks_.onLeftDown(pt, shift);
            return 0;
        }

        case WM_RBUTTONDOWN: {
            Vec2 pt{static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam))};
            SetCapture(hwnd_);
            capturing_ = true;
            if (callbacks_.onRightDown) callbacks_.onRightDown(pt);
            return 0;
        }

        case WM_MOUSEMOVE: {
            Vec2 pt{static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam))};
            if (callbacks_.onMouseMove) callbacks_.onMouseMove(pt);
            return 0;
        }

        case WM_CONTEXTMENU:
            return 0;

        case WM_LBUTTONUP: {
            Vec2 pt{static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam))};
            // Clear capturing_ BEFORE ReleaseCapture() so synchronous WM_CAPTURECHANGED doesn't cancel the throw!
            if (capturing_) {
                capturing_ = false;
                ReleaseCapture();
            }
            if (callbacks_.onLeftUp) callbacks_.onLeftUp(pt);
            return 0;
        }

        case WM_RBUTTONUP: {
            Vec2 pt{static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam))};
            if (capturing_) {
                capturing_ = false;
                ReleaseCapture();
            }
            if (callbacks_.onRightUp) callbacks_.onRightUp(pt);
            return 0;
        }

        case WM_CAPTURECHANGED:
            if (capturing_) {
                capturing_ = false;
                if (callbacks_.onCancel) callbacks_.onCancel();
            }
            return 0;

        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE && capturing_) {
                capturing_ = false;
                ReleaseCapture();
                if (callbacks_.onCancel) callbacks_.onCancel();
                return 0;
            }
            break;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace desktopsnow
