#pragma once

#include "desktopsnow/core/Types.hpp"

#include <string>
#include <unordered_map>
#include <vector>
#include <windows.h>

namespace desktopsnow {

class WindowTracker {
public:
    WindowTracker();
    ~WindowTracker();

    WindowTracker(const WindowTracker&) = delete;
    WindowTracker& operator=(const WindowTracker&) = delete;

    // Installs out-of-context WinEvent hooks for low-overhead event-driven tracking.
    void StartHooks();
    void StopHooks();

    bool ConsumeDirty();
    void MarkDirty();

    // Refreshes visible window list, taskbar list, and per-monitor suppression flags.
    void Refresh(const std::vector<MonitorInfo>& monitors, DWORD ownPid, bool pauseOnFullscreen);

    const std::vector<TrackedWindow>& GetOrderedWindows() const { return orderedWindows_; }
    const std::vector<TrackedWindow>& GetTaskbars() const { return taskbars_; }

    bool IsMonitorSuppressed(const std::wstring& deviceName) const;
    const std::unordered_map<std::wstring, bool>& GetSuppressedMap() const { return monitorSuppressed_; }

    // Public callback entry used by static WinEventProc.
    void OnWinEvent(DWORD event, HWND hwnd, LONG idObject);

private:
    std::vector<HWINEVENTHOOK> hooks_;
    std::vector<TrackedWindow> orderedWindows_;
    std::vector<TrackedWindow> taskbars_;
    std::unordered_map<std::wstring, bool> monitorSuppressed_;
    volatile LONG dirty_ = 1;
};

} // namespace desktopsnow
