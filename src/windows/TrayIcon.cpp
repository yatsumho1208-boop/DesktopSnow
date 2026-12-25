#include "desktopsnow/windows/TrayIcon.hpp"
#include "desktopsnow/core/Math.hpp"

#include <cmath>
#include <shellapi.h>
#include <vector>

namespace desktopsnow {

TrayIcon::TrayIcon() {
    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");
}

TrayIcon::~TrayIcon() {
    Remove();
    if (icon_) {
        DestroyIcon(icon_);
        icon_ = nullptr;
    }
}

HICON TrayIcon::CreateSnowflakeIcon() {
    constexpr int W = 32;
    constexpr int H = 32;

    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(BITMAPV5HEADER);
    bi.bV5Width = W;
    bi.bV5Height = -H; // top-down
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC hdc = GetDC(nullptr);
    HBITMAP colorBmp = CreateDIBSection(hdc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, hdc);
    if (!colorBmp || !bits) return nullptr;

    auto* px = static_cast<uint32_t*>(bits);
    std::vector<float> alpha(W * H, 0.0f);

    const float cx = 15.5f;
    const float cy = 15.5f;

    auto drawSegment = [&](float x0, float y0, float x1, float y1, float halfWidth) {
        float dx = x1 - x0;
        float dy = y1 - y0;
        float lenSq = dx * dx + dy * dy;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                float t = lenSq > 1e-5f ? Clamp(((x - x0) * dx + (y - y0) * dy) / lenSq, 0.0f, 1.0f) : 0.0f;
                float px0 = x0 + t * dx;
                float py0 = y0 + t * dy;
                float dist = std::sqrt((x - px0) * (x - px0) + (y - py0) * (y - py0));
                float a = Clamp((halfWidth + 0.7f - dist) / 1.1f, 0.0f, 1.0f);
                auto idx = static_cast<size_t>(y * W + x);
                if (a > alpha[idx]) alpha[idx] = a;
            }
        }
    };

    // Crisp 6-point snowflake
    for (int k = 0; k < 6; ++k) {
        float ang = k * (kPi / 3.0f) - kPi * 0.5f;
        float ca = std::cos(ang);
        float sa = std::sin(ang);
        float ex = cx + ca * 13.0f;
        float ey = cy + sa * 13.0f;
        drawSegment(cx, cy, ex, ey, 1.15f);

        // Branches
        for (float d : {6.2f, 9.8f}) {
            float bx = cx + ca * d;
            float by = cy + sa * d;
            float blen = (d < 8.0f) ? 4.2f : 3.0f;
            for (float side : {-1.0f, 1.0f}) {
                float bang = ang + side * 0.95f;
                drawSegment(bx, by, bx + std::cos(bang) * blen, by + std::sin(bang) * blen, 0.85f);
            }
        }
    }

    // Center ice-blue backing glow + pure white flake
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            float dx = x - cx;
            float dy = y - cy;
            float r = std::sqrt(dx * dx + dy * dy);
            float bgA = Clamp((15.5f - r) / 2.2f, 0.0f, 1.0f) * 0.85f;
            float fgA = alpha[static_cast<size_t>(y * W + x)];

            // Deep winter blue circle with crisp white snowflake
            float outA = fgA + bgA * (1.0f - fgA);
            uint8_t a = static_cast<uint8_t>(Clamp(outA * 255.0f, 0.0f, 255.0f));
            uint8_t rv = 0, gv = 0, bv = 0;
            if (outA > 1e-4f) {
                float rr = (1.0f * fgA + 0.14f * bgA * (1.0f - fgA)) / outA;
                float gg = (1.0f * fgA + 0.42f * bgA * (1.0f - fgA)) / outA;
                float bb = (1.0f * fgA + 0.78f * bgA * (1.0f - fgA)) / outA;
                rv = static_cast<uint8_t>(Clamp(rr * 255.0f, 0.0f, 255.0f));
                gv = static_cast<uint8_t>(Clamp(gg * 255.0f, 0.0f, 255.0f));
                bv = static_cast<uint8_t>(Clamp(bb * 255.0f, 0.0f, 255.0f));
            }
            px[y * W + x] = (uint32_t(a) << 24) | (uint32_t(rv) << 16) | (uint32_t(gv) << 8) | uint32_t(bv);
        }
    }

    HBITMAP maskBmp = CreateBitmap(W, H, 1, 1, nullptr);
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmMask = maskBmp;
    ii.hbmColor = colorBmp;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(colorBmp);
    DeleteObject(maskBmp);
    return hIcon;
}

bool TrayIcon::Create(HWND ownerHwnd) {
    ownerHwnd_ = ownerHwnd;
    if (!icon_) {
        icon_ = CreateSnowflakeIcon();
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = ownerHwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON_CALLBACK;
    nid.hIcon = icon_;
    wcscpy_s(nid.szTip, L"DesktopSnow — Interactive Desktop Snowfall");

    added_ = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    if (added_) {
        nid.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid);
    }
    return added_;
}

void TrayIcon::Remove() {
    if (!added_ || !ownerHwnd_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = ownerHwnd_;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    added_ = false;
}

void TrayIcon::RestoreAfterExplorerRestart() {
    added_ = false;
    if (ownerHwnd_) {
        Create(ownerHwnd_);
    }
}

void TrayIcon::ShowContextMenu(bool paused, bool startWithWindows, bool shovelMode) {
    if (!ownerHwnd_) return;

    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, ID_TRAY_SETTINGS, L"Settings...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (shovelMode ? MF_CHECKED : 0), ID_TRAY_SHOVEL_MODE, L"Shovel Mode (Remove Snow)");
    AppendMenuW(menu, MF_STRING, ID_TRAY_ADD_FIREPLACE, L"Add Fireplace");
    AppendMenuW(menu, MF_STRING, ID_TRAY_CLEAR_FIREPLACES, L"Remove All Fireplaces");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_PAUSE_RESUME, paused ? L"Resume Simulation" : L"Pause Simulation");
    AppendMenuW(menu, MF_STRING, ID_TRAY_CLEAR_SNOW, L"Clear Accumulated Snow");
    AppendMenuW(menu, MF_STRING, ID_TRAY_CLEAR_BALLS, L"Clear Snowballs && Snowmen");
    AppendMenuW(menu, MF_STRING, ID_TRAY_SAVE_SCENE, L"Save Scene Now");
    AppendMenuW(menu, MF_STRING, ID_TRAY_RESET_ENV, L"Reset Environment");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (startWithWindows ? MF_CHECKED : 0), ID_TRAY_STARTUP, L"Start with Windows");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit DesktopSnow");

    SetMenuDefaultItem(menu, ID_TRAY_SETTINGS, FALSE);

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(ownerHwnd_);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, ownerHwnd_, nullptr);
    PostMessageW(ownerHwnd_, WM_NULL, 0, 0);

    DestroyMenu(menu);
}

void TrayIcon::ShowBalloon(const wchar_t* title, const wchar_t* message) {
    if (!added_ || !ownerHwnd_) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = ownerHwnd_;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO;
    wcsncpy_s(nid.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(nid.szInfo, message, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

} // namespace desktopsnow
