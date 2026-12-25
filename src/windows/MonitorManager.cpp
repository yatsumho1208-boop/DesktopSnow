#include "desktopsnow/windows/MonitorManager.hpp"

#include <algorithm>
#include <cmath>
#include <shellscalingapi.h>

namespace desktopsnow {

namespace {

BOOL CALLBACK EnumMonitorsProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam) {
    auto* list = reinterpret_cast<std::vector<MonitorInfo>*>(lParam);

    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(hMonitor, &mi)) {
        return TRUE;
    }

    MonitorInfo info;
    info.hMonitor = hMonitor;
    info.deviceName = mi.szDevice;
    info.bounds = {mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right, mi.rcMonitor.bottom};
    info.workArea = {mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom};
    info.isPrimary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    info.isPortrait = info.bounds.Width() < info.bounds.Height();

    UINT dpiX = 96;
    UINT dpiY = 96;
    if (SUCCEEDED(GetDpiForMonitor(hMonitor, MDT_EFFECTIVE_DPI, &dpiX, &dpiY))) {
        info.dpiX = dpiX;
        info.dpiY = dpiY;
    }
    info.scaleFactor = static_cast<float>(info.dpiX) / 96.0f;

    list->push_back(std::move(info));
    return TRUE;
}

} // namespace

bool MonitorManager::Refresh() {
    std::vector<MonitorInfo> next;
    EnumDisplayMonitors(nullptr, nullptr, EnumMonitorsProc, reinterpret_cast<LPARAM>(&next));

    // Deterministic order: primary first, then left-to-right, top-to-bottom.
    std::sort(next.begin(), next.end(), [](const MonitorInfo& a, const MonitorInfo& b) {
        if (a.isPrimary != b.isPrimary) return a.isPrimary;
        if (a.bounds.left != b.bounds.left) return a.bounds.left < b.bounds.left;
        return a.bounds.top < b.bounds.top;
    });

    bool changed = ConfigurationsDiffer(monitors_, next);
    monitors_ = std::move(next);
    return changed;
}

int MonitorManager::FindMonitorIndexAtPoint(float gx, float gy) const {
    int32_t ix = static_cast<int32_t>(std::floor(gx));
    int32_t iy = static_cast<int32_t>(std::floor(gy));
    for (size_t i = 0; i < monitors_.size(); ++i) {
        if (monitors_[i].bounds.Contains(ix, iy)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int MonitorManager::FindMonitorIndexForRect(const RectI& rect) const {
    int bestIdx = -1;
    int64_t bestArea = 0;
    for (size_t i = 0; i < monitors_.size(); ++i) {
        const auto& b = monitors_[i].bounds;
        int32_t ix0 = std::max(rect.left, b.left);
        int32_t iy0 = std::max(rect.top, b.top);
        int32_t ix1 = std::min(rect.right, b.right);
        int32_t iy1 = std::min(rect.bottom, b.bottom);
        if (ix1 > ix0 && iy1 > iy0) {
            int64_t area = static_cast<int64_t>(ix1 - ix0) * static_cast<int64_t>(iy1 - iy0);
            if (area > bestArea) {
                bestArea = area;
                bestIdx = static_cast<int>(i);
            }
        }
    }
    return bestIdx;
}

bool MonitorManager::ConfigurationsDiffer(const std::vector<MonitorInfo>& a, const std::vector<MonitorInfo>& b) {
    if (a.size() != b.size()) return true;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].deviceName != b[i].deviceName) return true;
        if (a[i].bounds.left != b[i].bounds.left ||
            a[i].bounds.top != b[i].bounds.top ||
            a[i].bounds.right != b[i].bounds.right ||
            a[i].bounds.bottom != b[i].bounds.bottom) return true;
        if (a[i].workArea.left != b[i].workArea.left ||
            a[i].workArea.top != b[i].workArea.top ||
            a[i].workArea.right != b[i].workArea.right ||
            a[i].workArea.bottom != b[i].workArea.bottom) return true;
        if (a[i].dpiX != b[i].dpiX || a[i].dpiY != b[i].dpiY) return true;
        if (a[i].isPrimary != b[i].isPrimary) return true;
    }
    return false;
}

} // namespace desktopsnow
