#pragma once

#include "desktopsnow/core/Math.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace desktopsnow {

// Lightweight uniform spatial hash grid for snowball-snowball collision broad phase.
// Reuses bucket vectors across ticks to minimize heap allocations.
class SpatialGrid {
public:
    explicit SpatialGrid(float cellSize = 96.0f) : cellSize_(cellSize) {}

    void Clear() {
        for (auto& kv : cells_) {
            kv.second.clear();
        }
    }

    void Insert(uint32_t index, float x, float y, float radius) {
        int minCx = CellCoord(x - radius);
        int maxCx = CellCoord(x + radius);
        int minCy = CellCoord(y - radius);
        int maxCy = CellCoord(y + radius);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                cells_[PackKey(cx, cy)].push_back(index);
            }
        }
    }

    void QueryRadius(float x, float y, float radius, std::vector<uint32_t>& outIndices) const {
        outIndices.clear();
        int minCx = CellCoord(x - radius);
        int maxCx = CellCoord(x + radius);
        int minCy = CellCoord(y - radius);
        int maxCy = CellCoord(y + radius);
        for (int cy = minCy; cy <= maxCy; ++cy) {
            for (int cx = minCx; cx <= maxCx; ++cx) {
                auto it = cells_.find(PackKey(cx, cy));
                if (it == cells_.end()) continue;
                for (uint32_t idx : it->second) {
                    bool seen = false;
                    for (uint32_t existing : outIndices) {
                        if (existing == idx) { seen = true; break; }
                    }
                    if (!seen) outIndices.push_back(idx);
                }
            }
        }
    }

private:
    int CellCoord(float v) const {
        return static_cast<int>(std::floor(v / cellSize_));
    }

    static uint64_t PackKey(int cx, int cy) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) |
               static_cast<uint64_t>(static_cast<uint32_t>(cy));
    }

    float cellSize_ = 96.0f;
    std::unordered_map<uint64_t, std::vector<uint32_t>> cells_;
};

} // namespace desktopsnow
