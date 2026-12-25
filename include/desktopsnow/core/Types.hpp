#pragma once

#include "desktopsnow/core/Math.hpp"

#include <cstdint>
#include <string>
#include <vector>
#include <windows.h>

namespace desktopsnow {

struct MonitorInfo {
    HMONITOR hMonitor = nullptr;
    std::wstring deviceName;
    RectI bounds;       // Virtual desktop coordinates (may have negative X or Y)
    RectI workArea;     // Work area excluding taskbar/appbars
    uint32_t dpiX = 96;
    uint32_t dpiY = 96;
    float scaleFactor = 1.0f;
    bool isPrimary = false;
    bool isPortrait = false;

    int32_t Width() const { return bounds.Width(); }
    int32_t Height() const { return bounds.Height(); }

    Vec2 GlobalToLocal(float gx, float gy) const {
        return {gx - static_cast<float>(bounds.left), gy - static_cast<float>(bounds.top)};
    }

    Vec2 LocalToGlobal(float lx, float ly) const {
        return {lx + static_cast<float>(bounds.left), ly + static_cast<float>(bounds.top)};
    }
};

enum class SurfaceKind : uint8_t {
    ScreenFloor = 0,
    Taskbar = 1,
    WindowTop = 2
};

struct Interval {
    float left = 0.0f;
    float right = 0.0f;
};

struct SurfaceSegment {
    uint64_t id = 0;               // 0 for taskbar/floor, hwnd integer for window tops
    HWND hwnd = nullptr;
    SurfaceKind kind = SurfaceKind::ScreenFloor;
    float localLeft = 0.0f;        // Monitor-local left X (after rounded-corner inset)
    float localRight = 0.0f;       // Monitor-local right X
    float localY = 0.0f;           // Monitor-local top edge Y
    float windowLeft = 0.0f;       // Full window rect (monitor-local)
    float windowTop = 0.0f;
    float windowWidth = 0.0f;
    float windowHeight = 0.0f;
    std::vector<Interval> visibleIntervals; // Unoccluded horizontal intervals in monitor-local coords
};

struct TrackedWindow {
    HWND hwnd = nullptr;
    std::wstring className;
    RectI rect; // Visual frame bounds (DWMWA_EXTENDED_FRAME_BOUNDS) in virtual screen coords
    bool isMaximized = false;
    bool isFullscreen = false;
    bool isTaskbar = false;
};

struct SplashParticle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 2.0f;
    float life = 0.0f;
    float maxLife = 0.5f;
    float opacity = 0.9f;
};

struct CrossMonitorParticle {
    int targetMonitorIndex = -1;
    float globalX = 0.0f;
    float globalY = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 2.0f;
    float rotation = 0.0f;
    float rotationSpeed = 0.0f;
    float mass = 1.0f;
    float opacity = 0.8f;
    uint8_t shape = 0;
    float phase = 0.0f;
    float wobbleFreq = 1.0f;
    float wobbleAmp = 10.0f;
};

struct CrossMonitorBall {
    int targetMonitorIndex = -1;
    float globalX = 0.0f;
    float globalY = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 14.0f;
    float angle = 0.0f;
    float angularVel = 0.0f;
    uint32_t speckleSeed = 0;
};

} // namespace desktopsnow
