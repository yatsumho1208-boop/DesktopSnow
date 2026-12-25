#pragma once

#include "desktopsnow/core/Types.hpp"

#include <vector>

namespace desktopsnow {

class MonitorManager {
public:
    bool Refresh();

    const std::vector<MonitorInfo>& GetMonitors() const { return monitors_; }

    // Returns index of monitor containing global point (gx, gy), or -1 if none.
    int FindMonitorIndexAtPoint(float gx, float gy) const;

    // Returns index of monitor overlapping rect the most, or -1 if none.
    int FindMonitorIndexForRect(const RectI& rect) const;

    // Returns true if two monitors differ in configuration (count, bounds, DPI, device names).
    static bool ConfigurationsDiffer(const std::vector<MonitorInfo>& a, const std::vector<MonitorInfo>& b);

private:
    std::vector<MonitorInfo> monitors_;
};

} // namespace desktopsnow
