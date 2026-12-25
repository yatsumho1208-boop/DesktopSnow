#pragma once

#include "desktopsnow/core/Math.hpp"
#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/settings/Settings.hpp"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace desktopsnow {

struct SnowStrip {
    uint64_t surfaceId = 0;
    SurfaceKind kind = SurfaceKind::Taskbar;
    float localX = 0.0f;
    float localY = 0.0f;
    float width = 0.0f;
    float cellSize = 4.0f;
    float maxDepth = 38.0f;
    std::vector<float> height;         // Accumulated depth above localY
    std::vector<uint8_t> visibleMask;  // 1 if unoccluded, 0 if hidden behind another window
    bool dirty = true;

    size_t CellCount() const { return height.size(); }

    int XToCell(float x) const {
        if (height.empty()) return -1;
        int idx = static_cast<int>((x - localX) / cellSize);
        if (idx < 0 || idx >= static_cast<int>(height.size())) return -1;
        return idx;
    }

    float SampleHeight(float x) const {
        if (height.empty()) return 0.0f;
        float fx = (x - localX) / cellSize - 0.5f;
        if (fx < 0.0f || fx >= static_cast<float>(height.size() - 1)) {
            int i = XToCell(x);
            if (i < 0) return 0.0f;
            return visibleMask[static_cast<size_t>(i)] ? height[static_cast<size_t>(i)] : 0.0f;
        }
        int i0 = static_cast<int>(fx);
        int i1 = i0 + 1;
        float t = fx - static_cast<float>(i0);
        float h0 = visibleMask[static_cast<size_t>(i0)] ? height[static_cast<size_t>(i0)] : 0.0f;
        float h1 = visibleMask[static_cast<size_t>(i1)] ? height[static_cast<size_t>(i1)] : 0.0f;
        return Lerp(h0, h1, t);
    }

    float SampleSurfaceY(float x) const {
        return localY - SampleHeight(x);
    }
};

struct SnowHit {
    bool hit = false;
    uint64_t surfaceId = 0;
    float surfaceY = 0.0f;
    float depth = 0.0f;
};

struct FallingSnowClump {
    float x = 0.0f;
    float y = 0.0f;
    float depth = 0.0f;
    float width = 4.0f;
    float vxHint = 0.0f;
    float vyHint = 0.0f;
};

class SnowAccumulation {
public:
    SnowAccumulation() = default;

    void Clear();
    void SyncSurfaces(
        const std::vector<SurfaceSegment>& surfaces,
        float scaleFactor,
        const AccumulationSettings& settings,
        std::vector<FallingSnowClump>* outFalling = nullptr);

    // Deposits snow on a specific surface at localX. Returns true if deposited.
    bool Deposit(uint64_t surfaceId, float localX, float amount, float spreadCells = 2.0f);

    // Smooths steep slopes (angle-of-repose relaxation) and tapers edges.
    void RelaxStep(float dt);

    // Carves snow within radius around (localX, localY). Returns total volume removed (in px^2 units).
    float CarveSnow(float localX, float localY, float radius, float sensitivity, uint64_t preferredSurfaceId = 0);

    // Gradually shaves a thin top ribbon across the snowball's bottom contact patch proportional to horizontal roll travel.
    // Standing still or moving vertically carves zero snow, so snowballs never vacuum entire drifts at once.
    float RollCarveSnow(
        float localX,
        float bottomY,
        float ballRadius,
        float rollDistDx,
        float sensitivity,
        uint64_t preferredSurfaceId = 0);

    // Completely deletes accumulated snow down to 0 px within halfWidth around (localX, localY).
    float ShovelClearSnow(float localX, float localY, float halfWidth, uint64_t preferredSurfaceId = 0);

    // Smoothly melts snow within radius using quadratic distance falloff (fastest at center).
    float MeltInRadius(float x, float y, float radius, float meltRatePxPerSec, float dt);

    // Finds the snow surface directly beneath (localX, bottomY) for clean snowball placement & taskbar protection.
    bool QuerySupportSurfaceY(
        float localX,
        float bottomY,
        float ballRadius,
        float scaleFactor,
        float& outSupportY,
        uint64_t& outSurfaceId) const;

    // Carves a crater on impact and pushes displaced snow into neighboring ridges.
    void DisplaceImpact(float localX, float localY, float radius, float energy, std::vector<SplashParticle>& outSplash, Rng& rng);

    // Tests if a cursor point is inside an unoccluded snow pile (for click-through switching).
    SnowHit HitTest(float localX, float localY) const;

    // Tests if a falling snowflake at (x, y) hits any visible snow surface.
    bool TryLandFlake(float x, float y, float radius, float accumAmount, const std::vector<SurfaceSegment>& surfaces);

    const std::unordered_map<uint64_t, SnowStrip>& Strips() const { return strips_; }
    std::unordered_map<uint64_t, SnowStrip>& MutableStrips() { return strips_; }

    const SnowStrip* FindStrip(uint64_t surfaceId) const;
    SnowStrip* FindMutableStrip(uint64_t surfaceId);

    // Saves/restores taskbar snow heights for persistent scenes.
    void ExportTaskbar(float& outCellSize, std::vector<float>& outHeights) const;
    void ImportTaskbar(float cellSize, const std::vector<float>& heights);

    // Total accumulated volume (useful for tests/stats).
    float TotalVolume() const;

private:
    std::unordered_map<uint64_t, SnowStrip> strips_;
    float relaxTimer_ = 0.0f;
    // Pending taskbar restore if imported before first SyncSurfaces call
    bool hasPendingTaskbar_ = false;
    float pendingTaskbarCellSize_ = 4.0f;
    std::vector<float> pendingTaskbarHeights_;
};

} // namespace desktopsnow
