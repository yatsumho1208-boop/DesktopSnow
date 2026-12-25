#pragma once

#include "desktopsnow/core/Types.hpp"

#include <vector>

namespace desktopsnow {

// Pure, unit-testable surface extractor.
// orderedWindows must be sorted front-to-back in Z-order.
std::vector<SurfaceSegment> ExtractMonitorSurfaces(
    const MonitorInfo& monitor,
    const std::vector<TrackedWindow>& orderedWindows,
    const std::vector<TrackedWindow>& taskbars);

// Helper that subtracts an occluding horizontal span [occL, occR] from a list of intervals.
void SubtractInterval(std::vector<Interval>& intervals, float occL, float occR, float minWidth);

} // namespace desktopsnow
