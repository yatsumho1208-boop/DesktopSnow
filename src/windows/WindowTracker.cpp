#include "desktopsnow/windows/WindowTracker.hpp"
#include "desktopsnow/core/Logger.hpp"

#include <algorithm>
#include <dwmapi.h>
#include <shellapi.h>

namespace desktopsnow {

namespace {

WindowTracker* g_trackerInstance = nullptr;

VOID CALLBACK StaticWinEventProc(
    HWINEVENTHOOK,
    DWORD event,
    HWND hwnd,
    LONG idObject,
    LONG,
    DWORD,
    DWORD) {
    if (g_trackerInstance) {
        g_trackerInstance->OnWinEvent(event, hwnd, idObject);
    }
}

bool IsIgnoredShellClass(const std::wstring& cls) {
    return cls == L"Progman" ||
           cls == L"WorkerW" ||
           cls == L"NotifyIconOverflowWindow" ||
           cls == L"MultitaskingViewFrame" ||
           cls == L"ForegroundStaging" ||
           cls == L"Windows.UI.Core.CoreWindow" ||
           cls == L"Shell_InputSwitchTopLevelWindow" ||
           cls == L"TaskListThumbnailWnd" ||
           cls == L"IME" ||
           cls == L"MSCTFIME UI";
}

bool IsTaskbarClass(const std::wstring& cls) {
    return cls == L"Shell_TrayWnd" || cls == L"Shell_SecondaryTrayWnd";
}

bool GetVisualWindowRect(HWND hwnd, RectI& outRect) {
    RECT rc{};
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc)))) {
        outRect = {rc.left, rc.top, rc.right, rc.bottom};
        return true;
    }
    if (GetWindowRect(hwnd, &rc)) {
        outRect = {rc.left, rc.top, rc.right, rc.bottom};
        return true;
    }
    return false;
}

bool IsWindowCloaked(HWND hwnd) {
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked)))) {
        return cloaked != 0;
    }
    return false;
}

struct EnumContext {
    DWORD ownPid = 0;
    std::vector<TrackedWindow>* windows = nullptr;
    std::vector<TrackedWindow>* taskbars = nullptr;
    const std::vector<MonitorInfo>* monitors = nullptr;
};

int64_t IntersectionArea(const RectI& a, const RectI& b) {
    int32_t x0 = std::max(a.left, b.left);
    int32_t y0 = std::max(a.top, b.top);
    int32_t x1 = std::min(a.right, b.right);
    int32_t y1 = std::min(a.bottom, b.bottom);
    if (x1 <= x0 || y1 <= y0) return 0;
    return static_cast<int64_t>(x1 - x0) * static_cast<int64_t>(y1 - y0);
}

BOOL CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<EnumContext*>(lParam);

    if (!IsWindowVisible(hwnd)) return TRUE;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == ctx->ownPid) return TRUE;

    wchar_t classBuf[128]{};
    int classLen = GetClassNameW(hwnd, classBuf, static_cast<int>(std::size(classBuf)));
    std::wstring cls(classBuf, classLen > 0 ? static_cast<size_t>(classLen) : 0);

    if (IsTaskbarClass(cls)) {
        RectI rc{};
        if (GetWindowRect(hwnd, reinterpret_cast<LPRECT>(&rc))) {
            TrackedWindow tw;
            tw.hwnd = hwnd;
            tw.className = std::move(cls);
            tw.rect = rc;
            tw.isTaskbar = true;
            ctx->taskbars->push_back(std::move(tw));
        }
        return TRUE;
    }

    if (IsIconic(hwnd)) return TRUE;
    if (IsIgnoredShellClass(cls)) return TRUE;
    if (IsWindowCloaked(hwnd)) return TRUE;

    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (exStyle & WS_EX_TOOLWINDOW) return TRUE;
    if (exStyle & WS_EX_NOACTIVATE) return TRUE;

    // Skip fully transparent layered windows
    if (exStyle & WS_EX_LAYERED) {
        BYTE alpha = 255;
        DWORD flags = 0;
        if (GetLayeredWindowAttributes(hwnd, nullptr, &alpha, &flags)) {
            if ((flags & LWA_ALPHA) && alpha == 0) return TRUE;
        }
    }

    // Skip child/owned popup helpers without title bar unless they look like normal app windows
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    if (style & WS_CHILD) return TRUE;

    RectI rc{};
    if (!GetVisualWindowRect(hwnd, rc)) return TRUE;

    if (rc.Width() < 80 || rc.Height() < 32) return TRUE;

    TrackedWindow tw;
    tw.hwnd = hwnd;
    tw.className = std::move(cls);
    tw.rect = rc;
    tw.isMaximized = IsZoomed(hwnd) != FALSE;

    // Detect borderless fullscreen & effectively maximized windows on their primary monitor
    if (ctx->monitors) {
        for (const auto& mon : *ctx->monitors) {
            int64_t monArea = static_cast<int64_t>(mon.bounds.Width()) * static_cast<int64_t>(mon.bounds.Height());
            int64_t workArea = static_cast<int64_t>(mon.workArea.Width()) * static_cast<int64_t>(mon.workArea.Height());
            if (monArea <= 0 || workArea <= 0) continue;

            int64_t interMon = IntersectionArea(rc, mon.bounds);
            int64_t interWork = IntersectionArea(rc, mon.workArea);

            // Check fullscreen (covers entire monitor including taskbar)
            bool coversFull =
                rc.left <= mon.bounds.left + 2 &&
                rc.top <= mon.bounds.top + 2 &&
                rc.right >= mon.bounds.right - 2 &&
                rc.bottom >= mon.bounds.bottom - 2;
            if (coversFull && interMon >= static_cast<int64_t>(monArea * 0.99)) {
                tw.isFullscreen = true;
            }

            // Check effectively maximized (covers >= 96% of work area)
            if (!tw.isMaximized && interWork >= static_cast<int64_t>(workArea * 0.96)) {
                // Make sure it's not just a tiny desktop spanning trick; require aligned top & sides
                if (rc.left <= mon.workArea.left + 8 && rc.top <= mon.workArea.top + 8 &&
                    rc.right >= mon.workArea.right - 8 && rc.bottom >= mon.workArea.bottom - 8) {
                    tw.isMaximized = true;
                }
            }
        }
    }

    ctx->windows->push_back(std::move(tw));
    return TRUE;
}

} // namespace

WindowTracker::WindowTracker() {
    g_trackerInstance = this;
}

WindowTracker::~WindowTracker() {
    StopHooks();
    if (g_trackerInstance == this) {
        g_trackerInstance = nullptr;
    }
}

void WindowTracker::StartHooks() {
    if (!hooks_.empty()) return;

    auto addHook = [&](DWORD evMin, DWORD evMax) {
        HWINEVENTHOOK h = SetWinEventHook(
            evMin, evMax,
            nullptr,
            StaticWinEventProc,
            0, 0,
            WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        if (h) hooks_.push_back(h);
    };

    addHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND);
    addHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_SYSTEM_MINIMIZEEND);
    addHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_HIDE);
    addHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE);
    addHook(EVENT_OBJECT_CLOAKED, EVENT_OBJECT_UNCLOAKED);
}

void WindowTracker::StopHooks() {
    for (auto h : hooks_) {
        UnhookWinEvent(h);
    }
    hooks_.clear();
}

void WindowTracker::OnWinEvent(DWORD, HWND hwnd, LONG idObject) {
    if (!hwnd) return;
    if (idObject != OBJID_WINDOW) return;
    InterlockedExchange(&dirty_, 1);
}

bool WindowTracker::ConsumeDirty() {
    return InterlockedExchange(&dirty_, 0) != 0;
}

void WindowTracker::MarkDirty() {
    InterlockedExchange(&dirty_, 1);
}

void WindowTracker::Refresh(const std::vector<MonitorInfo>& monitors, DWORD ownPid, bool pauseOnFullscreen) {
    orderedWindows_.clear();
    taskbars_.clear();
    monitorSuppressed_.clear();

    for (const auto& mon : monitors) {
        monitorSuppressed_[mon.deviceName] = false;
    }

    EnumContext ctx;
    ctx.ownPid = ownPid;
    ctx.windows = &orderedWindows_;
    ctx.taskbars = &taskbars_;
    ctx.monitors = &monitors;
    EnumWindows(EnumWindowsProc, reinterpret_cast<LPARAM>(&ctx));

    // Evaluate per-monitor suppression (maximized or fullscreen window on that monitor)
    for (const auto& tw : orderedWindows_) {
        if (!tw.isMaximized && !(pauseOnFullscreen && tw.isFullscreen)) continue;

        int bestIdx = -1;
        int64_t bestArea = 0;
        for (size_t i = 0; i < monitors.size(); ++i) {
            int64_t area = IntersectionArea(tw.rect, monitors[i].bounds);
            if (area > bestArea) {
                bestArea = area;
                bestIdx = static_cast<int>(i);
            }
        }
        if (bestIdx >= 0) {
            monitorSuppressed_[monitors[static_cast<size_t>(bestIdx)].deviceName] = true;
        }
    }

    // Check D3D exclusive fullscreen / presentation mode notification state
    // (Do NOT include QUNS_BUSY, which triggers spuriously for normal topmost/overlay windows.)
    if (pauseOnFullscreen) {
        QUERY_USER_NOTIFICATION_STATE quns = QUNS_ACCEPTS_NOTIFICATIONS;
        if (SUCCEEDED(SHQueryUserNotificationState(&quns))) {
            if (quns == QUNS_RUNNING_D3D_FULL_SCREEN ||
                quns == QUNS_PRESENTATION_MODE) {
                HWND fg = GetForegroundWindow();
                if (fg) {
                    DWORD fgPid = 0;
                    GetWindowThreadProcessId(fg, &fgPid);
                    if (fgPid != ownPid) {
                        wchar_t clsBuf[128]{};
                        int clsLen = GetClassNameW(fg, clsBuf, static_cast<int>(std::size(clsBuf)));
                        std::wstring fgCls(clsBuf, clsLen > 0 ? static_cast<size_t>(clsLen) : 0);
                        RectI fgRect{};
                        if (!IsIgnoredShellClass(fgCls) && !IsTaskbarClass(fgCls) && GetVisualWindowRect(fg, fgRect)) {
                            HMONITOR hm = MonitorFromWindow(fg, MONITOR_DEFAULTTONULL);
                            for (const auto& mon : monitors) {
                                if (mon.hMonitor == hm) {
                                    int64_t monArea = static_cast<int64_t>(mon.bounds.Width()) * static_cast<int64_t>(mon.bounds.Height());
                                    if (monArea > 0 && IntersectionArea(fgRect, mon.bounds) >= static_cast<int64_t>(monArea * 0.95)) {
                                        monitorSuppressed_[mon.deviceName] = true;
                                    }
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

bool WindowTracker::IsMonitorSuppressed(const std::wstring& deviceName) const {
    auto it = monitorSuppressed_.find(deviceName);
    return (it != monitorSuppressed_.end()) ? it->second : false;
}

} // namespace desktopsnow
