#include "desktopsnow/windows/SurfaceExtractor.hpp"

#include <algorithm>
#include <cmath>

namespace desktopsnow {

void SubtractInterval(std::vector<Interval>& intervals, float occL, float occR, float minWidth) {
    if (occR <= occL || intervals.empty()) return;

    std::vector<Interval> next;
    next.reserve(intervals.size() + 1);

    for (const auto& iv : intervals) {
        // No overlap
        if (occR <= iv.left || occL >= iv.right) {
            if (iv.right - iv.left >= minWidth) {
                next.push_back(iv);
            }
            continue;
        }
        // Left remainder
        if (occL > iv.left && (occL - iv.left) >= minWidth) {
            next.push_back({iv.left, occL});
        }
        // Right remainder
        if (occR < iv.right && (iv.right - occR) >= minWidth) {
            next.push_back({occR, iv.right});
        }
    }

    intervals = std::move(next);
}

std::vector<SurfaceSegment> ExtractMonitorSurfaces(
    const MonitorInfo& monitor,
    const std::vector<TrackedWindow>& orderedWindows,
    const std::vector<TrackedWindow>& taskbars) {

    std::vector<SurfaceSegment> result;

    const float monW = static_cast<float>(monitor.Width());
    const float monH = static_cast<float>(monitor.Height());
    const float scale = monitor.scaleFactor;
    const float cornerInset = 6.0f * scale;
    const float minVisibleWidth = 24.0f * scale;

    std::vector<RectF> occluders;
    occluders.reserve(orderedWindows.size());

    // 1. Taskbar / ScreenFloor surface (id = 0)
    SurfaceSegment floorSeg;
    floorSeg.id = 0;
    floorSeg.hwnd = nullptr;
    floorSeg.kind = SurfaceKind::ScreenFloor;
    floorSeg.localLeft = 0.0f;
    floorSeg.localRight = monW;
    floorSeg.localY = monH - 2.0f;
    floorSeg.windowLeft = 0.0f;
    floorSeg.windowTop = monH - 2.0f;
    floorSeg.windowWidth = monW;
    floorSeg.windowHeight = 2.0f;

    for (const auto& tb : taskbars) {
        // Check if taskbar overlaps this monitor
        if (!tb.rect.Intersects(monitor.bounds)) continue;
        float tbLeft = static_cast<float>(tb.rect.left - monitor.bounds.left);
        float tbTop = static_cast<float>(tb.rect.top - monitor.bounds.top);
        float tbRight = static_cast<float>(tb.rect.right - monitor.bounds.left);
        float tbBottom = static_cast<float>(tb.rect.bottom - monitor.bounds.top);

        // Only treat bottom-docked horizontal taskbar as the floor snow surface
        if (tbBottom >= monH - 8.0f && tbTop > monH * 0.5f && (tbRight - tbLeft) > monW * 0.4f) {
            floorSeg.kind = SurfaceKind::Taskbar;
            floorSeg.hwnd = tb.hwnd;
            floorSeg.localLeft = std::max(0.0f, tbLeft);
            floorSeg.localRight = std::min(monW, tbRight);
            floorSeg.localY = tbTop;
            floorSeg.windowLeft = floorSeg.localLeft;
            floorSeg.windowTop = tbTop;
            floorSeg.windowWidth = floorSeg.localRight - floorSeg.localLeft;
            floorSeg.windowHeight = tbBottom - tbTop;
            break;
        }
    }

    // Fallback to workArea bottom if Shell_TrayWnd wasn't matched directly but workArea is shorter
    if (floorSeg.kind == SurfaceKind::ScreenFloor && monitor.workArea.bottom < monitor.bounds.bottom - 10) {
        float tbTop = static_cast<float>(monitor.workArea.bottom - monitor.bounds.top);
        floorSeg.kind = SurfaceKind::Taskbar;
        floorSeg.localY = tbTop;
        floorSeg.windowTop = tbTop;
        floorSeg.windowHeight = monH - tbTop;
    }

    floorSeg.visibleIntervals.push_back({floorSeg.localLeft, floorSeg.localRight});

    // 2. Walk normal windows front-to-back, computing unoccluded top-edge segments
    std::vector<SurfaceSegment> windowSegs;
    windowSegs.reserve(orderedWindows.size());

    for (const auto& w : orderedWindows) {
        if (w.isTaskbar || w.isMaximized || w.isFullscreen) continue;
        if (!w.rect.Intersects(monitor.bounds)) continue;

        float wl = static_cast<float>(w.rect.left - monitor.bounds.left);
        float wt = static_cast<float>(w.rect.top - monitor.bounds.top);
        float wr = static_cast<float>(w.rect.right - monitor.bounds.left);
        float wb = static_cast<float>(w.rect.bottom - monitor.bounds.top);

        // Always record window as an occluder for windows/taskbar behind it
        RectF winRect{wl, wt, wr, wb};

        // Top edge needs to be visible within monitor vertical bounds (with margin for snow pile)
        float edgeLeft = std::max(0.0f, wl + cornerInset);
        float edgeRight = std::min(monW, wr - cornerInset);
        bool topEdgeOnScreen = (wt >= 2.0f && wt <= floorSeg.localY - 6.0f && (edgeRight - edgeLeft) >= minVisibleWidth);

        if (topEdgeOnScreen) {
            std::vector<Interval> visible;
            visible.push_back({edgeLeft, edgeRight});

            for (const auto& occ : occluders) {
                // Occluder covers the top edge if it spans vertically across [wt - 2, wt + 6]
                if (occ.top <= wt + 4.0f && occ.bottom >= wt - 2.0f) {
                    SubtractInterval(visible, occ.left - 1.0f, occ.right + 1.0f, minVisibleWidth);
                    if (visible.empty()) break;
                }
            }

            // Even if fully occluded, we still push nothing so hidden windows don't get snow
            if (!visible.empty()) {
                SurfaceSegment seg;
                seg.id = static_cast<uint64_t>(reinterpret_cast<uintptr_t>(w.hwnd));
                seg.hwnd = w.hwnd;
                seg.kind = SurfaceKind::WindowTop;
                seg.localLeft = edgeLeft;
                seg.localRight = edgeRight;
                seg.localY = wt;
                seg.windowLeft = wl;
                seg.windowTop = wt;
                seg.windowWidth = wr - wl;
                seg.windowHeight = wb - wt;
                seg.visibleIntervals = std::move(visible);
                windowSegs.push_back(std::move(seg));
            }
        }

        // Also subtract window from taskbar floor visibility if it overlaps taskbar top
        if (winRect.top <= floorSeg.localY + 4.0f && winRect.bottom >= floorSeg.localY - 2.0f) {
            SubtractInterval(floorSeg.visibleIntervals, winRect.left - 1.0f, winRect.right + 1.0f, minVisibleWidth);
        }

        occluders.push_back(winRect);
    }

    // Store floor first, then windows front-to-back (or back-to-front for drawing)
    result.push_back(std::move(floorSeg));
    // Reverse windowSegs so callers iterating in order draw back-to-front cleanly
    for (auto it = windowSegs.rbegin(); it != windowSegs.rend(); ++it) {
        result.push_back(std::move(*it));
    }

    return result;
}

} // namespace desktopsnow
