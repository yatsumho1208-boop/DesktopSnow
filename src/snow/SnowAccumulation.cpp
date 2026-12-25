#include "desktopsnow/snow/SnowAccumulation.hpp"

#include <algorithm>
#include <cmath>

namespace desktopsnow {

void SnowAccumulation::Clear() {
    for (auto& kv : strips_) {
        std::fill(kv.second.height.begin(), kv.second.height.end(), 0.0f);
        kv.second.dirty = true;
    }
    hasPendingTaskbar_ = false;
    pendingTaskbarHeights_.clear();
}

void SnowAccumulation::SyncSurfaces(
    const std::vector<SurfaceSegment>& surfaces,
    float scaleFactor,
    const AccumulationSettings& settings,
    std::vector<FallingSnowClump>* outFalling) {

    const float cellSize = std::max(3.0f, 4.0f * scaleFactor);

    auto emitStripCells = [&](const SnowStrip& strip, size_t startIdx, size_t endIdx, size_t maxClumps) {
        if (!outFalling || startIdx >= endIdx || endIdx > strip.height.size()) return;
        size_t span = endIdx - startIdx;
        size_t stride = std::max<size_t>(1, span / std::max<size_t>(1, maxClumps));
        if (stride < 3) stride = 3; // Coalesce into natural ~12-16px clumps

        for (size_t i = startIdx; i < endIdx; i += stride) {
            float hSum = 0.0f;
            float xSum = 0.0f;
            int cnt = 0;
            size_t lim = std::min(endIdx, i + stride);
            for (size_t k = i; k < lim; ++k) {
                if (strip.visibleMask[k] && strip.height[k] >= 0.8f) {
                    hSum += strip.height[k];
                    xSum += strip.localX + (static_cast<float>(k) + 0.5f) * strip.cellSize;
                    ++cnt;
                }
            }
            if (cnt > 0) {
                float avgH = hSum / static_cast<float>(cnt);
                float avgX = xSum / static_cast<float>(cnt);
                outFalling->push_back({avgX, strip.localY - avgH * 0.5f, avgH, static_cast<float>(cnt) * strip.cellSize, 0.0f, 0.0f});
            }
        }
    };

    // Track which surface IDs still exist
    std::unordered_map<uint64_t, bool> alive;
    alive.reserve(surfaces.size());

    for (const auto& seg : surfaces) {
        alive[seg.id] = true;
        float width = std::max(cellSize, seg.localRight - seg.localLeft);
        size_t neededCells = std::max<size_t>(2, static_cast<size_t>(std::ceil(width / cellSize)));
        float maxDepth = settings.unlimitedDepth
            ? std::max(100.0f, seg.localY)
            : ((seg.kind == SurfaceKind::WindowTop)
                ? settings.windowMaxSnowDepth * scaleFactor
                : settings.maxSnowDepth * scaleFactor);

        auto it = strips_.find(seg.id);
        if (it == strips_.end()) {
            SnowStrip strip;
            strip.surfaceId = seg.id;
            strip.kind = seg.kind;
            strip.localX = seg.localLeft;
            strip.localY = seg.localY;
            strip.width = width;
            strip.cellSize = cellSize;
            strip.maxDepth = maxDepth;
            strip.height.assign(neededCells, 0.0f);
            strip.visibleMask.assign(neededCells, 0);
            strip.dirty = true;

            // Apply pending imported taskbar profile if available
            if (seg.id == 0 && hasPendingTaskbar_ && !pendingTaskbarHeights_.empty()) {
                for (size_t i = 0; i < neededCells; ++i) {
                    float gx = static_cast<float>(i) * cellSize;
                    size_t srcIdx = static_cast<size_t>(Clamp(
                        static_cast<int>(gx / pendingTaskbarCellSize_),
                        0, static_cast<int>(pendingTaskbarHeights_.size()) - 1));
                    strip.height[i] = Clamp(pendingTaskbarHeights_[srcIdx], 0.0f, maxDepth);
                }
                hasPendingTaskbar_ = false;
                pendingTaskbarHeights_.clear();
            }

            it = strips_.emplace(seg.id, std::move(strip)).first;
        } else {
            SnowStrip& strip = it->second;
            float dx = seg.localLeft - strip.localX;
            float dy = seg.localY - strip.localY;
            bool moved = (std::abs(dx) > 0.25f) || (std::abs(dy) > 0.25f);
            if (moved) {
                // Shed & drop snow naturally when a window is dragged or shaken!
                if (strip.kind == SurfaceKind::WindowTop && !strip.height.empty()) {
                    float moveDist = std::sqrt(dx * dx + dy * dy);
                    float downPull = std::max(0.0f, dy - 3.0f * scaleFactor);
                    float sideShake = std::max(0.0f, std::abs(dx) - 4.0f * scaleFactor);
                    float upJostle = std::max(0.0f, -dy - 6.0f * scaleFactor);

                    float baseShed = 0.0f;
                    if (downPull > 0.0f) baseShed += Clamp(downPull / (48.0f * scaleFactor), 0.08f, 0.65f);
                    if (sideShake > 0.0f) baseShed += Clamp(sideShake / (90.0f * scaleFactor), 0.05f, 0.38f);
                    if (upJostle > 0.0f) baseShed += Clamp(upJostle / (100.0f * scaleFactor), 0.04f, 0.22f);
                    baseShed = Clamp(baseShed, 0.0f, 0.72f);

                    if (baseShed > 0.02f && moveDist > 3.5f * scaleFactor) {
                        const size_t n = strip.height.size();
                        const size_t maxClumps = 24;
                        size_t stride = std::max<size_t>(3, n / maxClumps);
                        float oldLocalX = strip.localX;
                        float oldLocalY = strip.localY;
                        float vxTrail = Clamp(-dx * 2.2f, -140.0f * scaleFactor, 140.0f * scaleFactor);
                        float vyTrail = Clamp(-dy * 1.1f + 22.0f * scaleFactor, -45.0f * scaleFactor, 110.0f * scaleFactor);

                        for (size_t i = 0; i < n; i += stride) {
                            size_t lim = std::min(n, i + stride);
                            float shedSum = 0.0f;
                            float xSum = 0.0f;
                            int cnt = 0;

                            for (size_t k = i; k < lim; ++k) {
                                if (!strip.visibleMask[k] || strip.height[k] < 0.9f) continue;
                                // Snow slides off the trailing edge faster during horizontal drags
                                float tPos = (n > 1) ? static_cast<float>(k) / static_cast<float>(n - 1) : 0.5f;
                                float trailBias = 1.0f;
                                if (sideShake > 0.0f) {
                                    trailBias = (dx > 0.0f) ? Lerp(1.45f, 0.55f, tPos) : Lerp(0.55f, 1.45f, tPos);
                                }
                                float shedFrac = Clamp(baseShed * trailBias, 0.0f, 0.85f);
                                float removed = strip.height[k] * shedFrac;
                                if (removed > 0.35f) {
                                    strip.height[k] -= removed;
                                    shedSum += removed;
                                    xSum += oldLocalX + (static_cast<float>(k) + 0.5f) * strip.cellSize;
                                    ++cnt;
                                }
                            }

                            if (outFalling && cnt > 0) {
                                float avgShed = shedSum / static_cast<float>(cnt);
                                float avgX = xSum / static_cast<float>(cnt);
                                outFalling->push_back({
                                    avgX,
                                    oldLocalY - avgShed * 0.6f,
                                    avgShed,
                                    static_cast<float>(cnt) * strip.cellSize,
                                    vxTrail,
                                    vyTrail
                                });
                            }
                        }
                    }
                }

                strip.localX = seg.localLeft;
                strip.localY = seg.localY;
                strip.dirty = true;
            }
            strip.kind = seg.kind;
            strip.maxDepth = maxDepth;
            strip.width = width;

            if (strip.height.size() != neededCells) {
                // Emit falling clumps for overhang snow when a window shrinks horizontally
                if (neededCells < strip.height.size() && strip.kind == SurfaceKind::WindowTop) {
                    emitStripCells(strip, neededCells, strip.height.size(), 24);
                }
                std::vector<float> resized(neededCells, 0.0f);
                size_t copyCount = std::min(strip.height.size(), neededCells);
                for (size_t i = 0; i < copyCount; ++i) {
                    resized[i] = std::min(strip.height[i], maxDepth);
                }
                strip.height = std::move(resized);
                strip.visibleMask.assign(neededCells, 0);
                strip.dirty = true;
            }
        }

        SnowStrip& strip = it->second;
        bool maskChanged = false;
        for (size_t i = 0; i < strip.visibleMask.size(); ++i) {
            float cellCenter = strip.localX + (static_cast<float>(i) + 0.5f) * strip.cellSize;
            uint8_t vis = 0;
            for (const auto& iv : seg.visibleIntervals) {
                if (cellCenter >= iv.left && cellCenter <= iv.right) {
                    vis = 1;
                    break;
                }
            }
            if (strip.visibleMask[i] != vis) {
                strip.visibleMask[i] = vis;
                maskChanged = true;
            }
        }
        if (maskChanged) {
            strip.dirty = true;
        }
    }

    // Remove strips for windows that were closed, minimized, or left this monitor
    // Emit their accumulated snow as falling clumps so it drops naturally!
    for (auto it = strips_.begin(); it != strips_.end();) {
        if (alive.find(it->first) == alive.end()) {
            if (it->second.kind == SurfaceKind::WindowTop) {
                emitStripCells(it->second, 0, it->second.height.size(), 80);
            }
            it = strips_.erase(it);
        } else {
            ++it;
        }
    }
}

bool SnowAccumulation::Deposit(uint64_t surfaceId, float localX, float amount, float spreadCells) {
    auto it = strips_.find(surfaceId);
    if (it == strips_.end() || amount <= 0.0f) return false;
    SnowStrip& strip = it->second;

    int center = strip.XToCell(localX);
    if (center < 0) return false;
    if (!strip.visibleMask[static_cast<size_t>(center)]) return false;

    int span = std::max(1, static_cast<int>(std::ceil(spreadCells)));
    float sigma = std::max(0.8f, spreadCells * 0.65f);
    float invTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);

    float weightSum = 0.0f;
    for (int d = -span; d <= span; ++d) {
        int idx = center + d;
        if (idx < 0 || idx >= static_cast<int>(strip.height.size())) continue;
        if (!strip.visibleMask[static_cast<size_t>(idx)]) continue;
        weightSum += std::exp(-static_cast<float>(d * d) * invTwoSigmaSq);
    }
    if (weightSum <= 1e-5f) return false;

    bool changed = false;
    for (int d = -span; d <= span; ++d) {
        int idx = center + d;
        if (idx < 0 || idx >= static_cast<int>(strip.height.size())) continue;
        auto uidx = static_cast<size_t>(idx);
        if (!strip.visibleMask[uidx]) continue;

        float w = std::exp(-static_cast<float>(d * d) * invTwoSigmaSq) / weightSum;
        // Softly taper at the very ends of a window/ledge
        float edgeDist = static_cast<float>(std::min(idx, static_cast<int>(strip.height.size()) - 1 - idx));
        float taperRef = std::min(strip.maxDepth, 160.0f);
        float edgeCap = (strip.kind == SurfaceKind::WindowTop && edgeDist < 4.0f)
            ? taperRef * Lerp(0.32f, 1.0f, edgeDist / 4.0f)
            : strip.maxDepth;

        float prev = strip.height[uidx];
        strip.height[uidx] = std::min(edgeCap, prev + amount * w * 2.2f);
        if (std::abs(strip.height[uidx] - prev) > 0.001f) {
            changed = true;
        }
    }

    if (changed) strip.dirty = true;
    return changed;
}

void SnowAccumulation::RelaxStep(float dt) {
    relaxTimer_ += dt;
    if (relaxTimer_ < 0.08f) return; // Smooth ~12.5 Hz relaxation
    relaxTimer_ = 0.0f;

    const float maxSlope = 2.25f; // Richer natural drifts before flowing sideways
    const float transferRate = 0.26f;

    for (auto& kv : strips_) {
        SnowStrip& strip = kv.second;
        const size_t n = strip.height.size();
        if (n < 3) continue;

        bool changed = false;
        for (size_t i = 0; i + 1 < n; ++i) {
            if (!strip.visibleMask[i] || !strip.visibleMask[i + 1]) continue;
            float diff = strip.height[i] - strip.height[i + 1];
            if (std::abs(diff) > maxSlope) {
                float excess = (std::abs(diff) - maxSlope) * transferRate;
                if (diff > 0.0f) {
                    // Conserve snow volume: only transfer what the neighbor can actually accept
                    float room = std::max(0.0f, strip.maxDepth - strip.height[i + 1]);
                    float actual = std::min(excess, room);
                    if (actual > 1e-4f) {
                        strip.height[i] -= actual;
                        strip.height[i + 1] += actual;
                        changed = true;
                    }
                } else {
                    float room = std::max(0.0f, strip.maxDepth - strip.height[i]);
                    float actual = std::min(excess, room);
                    if (actual > 1e-4f) {
                        strip.height[i + 1] -= actual;
                        strip.height[i] += actual;
                        changed = true;
                    }
                }
            }
        }

        if (changed) strip.dirty = true;
    }
}

float SnowAccumulation::CarveSnow(float localX, float localY, float radius, float sensitivity, uint64_t preferredSurfaceId) {
    float totalRemoved = 0.0f;

    auto carveStrip = [&](SnowStrip& strip) {
        if (localY < strip.localY - strip.maxDepth - radius - 10.0f ||
            localY > strip.localY + radius + 6.0f) {
            return;
        }
        int i0 = std::max(0, strip.XToCell(localX - radius));
        int i1 = std::min(static_cast<int>(strip.height.size()) - 1,
            static_cast<int>((localX + radius - strip.localX) / strip.cellSize));
        if (i1 < i0) return;

        bool changed = false;
        for (int i = i0; i <= i1; ++i) {
            auto uidx = static_cast<size_t>(i);
            if (!strip.visibleMask[uidx] || strip.height[uidx] <= 0.05f) continue;

            float cx = strip.localX + (static_cast<float>(i) + 0.5f) * strip.cellSize;
            float dx = std::abs(cx - localX);
            if (dx >= radius) continue;

            float chord = std::sqrt(std::max(0.0f, radius * radius - dx * dx));
            float carveDepth = std::min(12.0f, chord * 0.30f * sensitivity);
            float removed = std::min(strip.height[uidx], carveDepth);
            if (removed > 0.01f) {
                strip.height[uidx] -= removed;
                totalRemoved += removed * strip.cellSize;
                changed = true;
            }
        }
        if (changed) strip.dirty = true;
    };

    if (preferredSurfaceId != 0) {
        if (auto* s = FindMutableStrip(preferredSurfaceId)) {
            carveStrip(*s);
            return totalRemoved;
        }
    }

    for (auto& kv : strips_) {
        carveStrip(kv.second);
    }
    return totalRemoved;
}

float SnowAccumulation::RollCarveSnow(
    float localX,
    float bottomY,
    float ballRadius,
    float rollDistDx,
    float sensitivity,
    uint64_t preferredSurfaceId) {

    if (rollDistDx < 1.0f || sensitivity <= 0.0f) return 0.0f;

    float totalRemoved = 0.0f;
    // Realistic narrow bottom contact patch (independent of huge ball diameter!)
    const float patchHalfW = Clamp(ballRadius * 0.35f, 8.0f, 32.0f);
    // Shave only a thin ribbon proportional to actual horizontal distance rolled
    const float maxLayer = Clamp(rollDistDx * 0.14f * sensitivity, 0.0f, 2.4f);

    auto rollStrip = [&](SnowStrip& strip) {
        if (localX < strip.localX - patchHalfW || localX > strip.localX + strip.width + patchHalfW) {
            return;
        }
        float centerH = strip.SampleHeight(localX);
        if (centerH <= 0.6f) return;
        float snowTopY = strip.localY - centerH;
        // Only shave snow when the snowball's bottom edge is actually resting on/touching the snow!
        if (std::abs(bottomY - snowTopY) > 16.0f && !(bottomY >= snowTopY - 4.0f && bottomY <= strip.localY + 4.0f)) {
            return;
        }

        int i0 = std::max(0, strip.XToCell(localX - patchHalfW));
        int i1 = std::min(static_cast<int>(strip.height.size()) - 1,
            static_cast<int>((localX + patchHalfW - strip.localX) / strip.cellSize));
        if (i1 < i0) return;

        bool changed = false;
        for (int i = i0; i <= i1; ++i) {
            auto uidx = static_cast<size_t>(i);
            if (!strip.visibleMask[uidx] || strip.height[uidx] <= 0.5f) continue;

            float cx = strip.localX + (static_cast<float>(i) + 0.5f) * strip.cellSize;
            float t = std::abs(cx - localX) / patchHalfW;
            if (t >= 1.0f) continue;

            float profile = 1.0f - t * t;
            float shave = maxLayer * profile;
            // Always leave a tiny frost skin until explicitly scooped away
            float avail = std::max(0.0f, strip.height[uidx] - 0.5f);
            float removed = std::min(avail, shave);
            if (removed > 0.01f) {
                strip.height[uidx] -= removed;
                totalRemoved += removed * strip.cellSize;
                changed = true;
            }
        }
        if (changed) strip.dirty = true;
    };

    if (preferredSurfaceId != 0) {
        if (auto* s = FindMutableStrip(preferredSurfaceId)) {
            rollStrip(*s);
            return totalRemoved;
        }
    }

    for (auto& kv : strips_) {
        rollStrip(kv.second);
    }
    return totalRemoved;
}

bool SnowAccumulation::QuerySupportSurfaceY(
    float localX,
    float bottomY,
    float ballRadius,
    float scaleFactor,
    float& outSupportY,
    uint64_t& outSurfaceId) const {

    bool found = false;
    float bestSurfaceY = 1e9f;
    uint64_t bestId = 0;

    for (const auto& kv : strips_) {
        const SnowStrip& strip = kv.second;
        if (localX + ballRadius * 0.2f < strip.localX || localX - ballRadius * 0.2f > strip.localX + strip.width) {
            continue;
        }
        int idx = strip.XToCell(Clamp(localX, strip.localX, strip.localX + strip.width - 0.1f));
        if (idx < 0 || !strip.visibleMask[static_cast<size_t>(idx)]) continue;

        float snowDepth = strip.SampleHeight(localX);
        float sink = std::min(snowDepth * 0.30f, std::min(ballRadius * 0.35f, 10.0f * scaleFactor));
        float surfaceY = strip.localY - snowDepth + sink;

        // Taskbar/floor (surfaceId=0) always acts as a hard lower bound so balls never hang over the taskbar.
        if (strip.surfaceId == 0) {
            if (!found || surfaceY < bestSurfaceY) {
                found = true;
                bestSurfaceY = surfaceY;
                bestId = 0;
            }
        } else if (bottomY <= strip.localY + 12.0f && bottomY >= surfaceY - 18.0f) {
            // Window top surface when placing ball gently near or onto it
            if (!found || surfaceY < bestSurfaceY) {
                found = true;
                bestSurfaceY = surfaceY;
                bestId = strip.surfaceId;
            }
        }
    }

    if (found) {
        outSupportY = bestSurfaceY;
        outSurfaceId = bestId;
    }
    return found;
}

float SnowAccumulation::ShovelClearSnow(float localX, float localY, float halfWidth, uint64_t preferredSurfaceId) {
    if (halfWidth <= 0.5f) return 0.0f;
    float totalRemoved = 0.0f;

    auto clearStrip = [&](SnowStrip& strip) {
        if (localY < strip.localY - strip.maxDepth - halfWidth - 16.0f ||
            localY > strip.localY + halfWidth + 12.0f) {
            return;
        }
        int i0 = std::max(0, strip.XToCell(localX - halfWidth));
        int i1 = std::min(static_cast<int>(strip.height.size()) - 1,
            static_cast<int>((localX + halfWidth - strip.localX) / strip.cellSize));
        if (i1 < i0) return;

        bool changed = false;
        for (int i = i0; i <= i1; ++i) {
            auto uidx = static_cast<size_t>(i);
            if (!strip.visibleMask[uidx] || strip.height[uidx] <= 0.01f) continue;

            float cx = strip.localX + (static_cast<float>(i) + 0.5f) * strip.cellSize;
            if (std::abs(cx - localX) > halfWidth) continue;

            totalRemoved += strip.height[uidx] * strip.cellSize;
            strip.height[uidx] = 0.0f;
            changed = true;
        }
        if (changed) strip.dirty = true;
    };

    if (preferredSurfaceId != 0) {
        if (auto* s = FindMutableStrip(preferredSurfaceId)) {
            clearStrip(*s);
            return totalRemoved;
        }
    }

    for (auto& kv : strips_) {
        clearStrip(kv.second);
    }
    return totalRemoved;
}

float SnowAccumulation::MeltInRadius(float x, float y, float radius, float meltRatePxPerSec, float dt) {
    if (radius <= 1.0f || meltRatePxPerSec <= 0.0f || dt <= 0.0f) return 0.0f;
    float totalMelted = 0.0f;
    const float rSq = radius * radius;

    for (auto& kv : strips_) {
        SnowStrip& strip = kv.second;
        if (strip.localX > x + radius || strip.localX + strip.width < x - radius) continue;
        // Skip strips way above/below the fireplace heat aura
        if (strip.localY > y + radius + 24.0f || strip.localY - strip.maxDepth < y - radius - 24.0f) continue;

        int i0 = std::max(0, strip.XToCell(x - radius));
        int i1 = std::min(static_cast<int>(strip.height.size()) - 1,
            static_cast<int>((x + radius - strip.localX) / strip.cellSize));
        if (i1 < i0) continue;

        bool changed = false;
        for (int i = i0; i <= i1; ++i) {
            auto uidx = static_cast<size_t>(i);
            if (!strip.visibleMask[uidx] || strip.height[uidx] <= 0.01f) continue;

            float cx = strip.localX + (static_cast<float>(i) + 0.5f) * strip.cellSize;
            float dx = cx - x;
            float topY = strip.localY - strip.height[uidx] * 0.5f;
            float dy = topY - y;
            float dSq = dx * dx + dy * dy;
            if (dSq >= rSq) continue;

            float norm = 1.0f - (dSq / rSq); // 1.0 at hearth center -> 0.0 at edge of heat radius
            float melt = meltRatePxPerSec * dt * (norm * norm * 0.85f + norm * 0.15f);
            float removed = std::min(strip.height[uidx], melt);
            if (removed > 0.001f) {
                strip.height[uidx] -= removed;
                if (strip.height[uidx] < 0.05f) strip.height[uidx] = 0.0f;
                totalMelted += removed * strip.cellSize;
                changed = true;
            }
        }
        if (changed) strip.dirty = true;
    }

    return totalMelted;
}

void SnowAccumulation::DisplaceImpact(
    float localX,
    float localY,
    float radius,
    float energy,
    std::vector<SplashParticle>& outSplash,
    Rng& rng) {

    float normEnergy = Clamp(energy / 400.0f, 0.25f, 2.2f);
    for (auto& kv : strips_) {
        SnowStrip& strip = kv.second;
        if (std::abs(localY - strip.localY) > strip.maxDepth + radius + 14.0f) continue;

        int center = strip.XToCell(localX);
        if (center < 0) continue;

        int halfCells = std::max(2, static_cast<int>(std::ceil(radius / strip.cellSize)));
        float displaced = 0.0f;
        bool changed = false;

        for (int d = -halfCells; d <= halfCells; ++d) {
            int idx = center + d;
            if (idx < 0 || idx >= static_cast<int>(strip.height.size())) continue;
            auto uidx = static_cast<size_t>(idx);
            if (!strip.visibleMask[uidx]) continue;

            float t = static_cast<float>(std::abs(d)) / static_cast<float>(halfCells);
            float scoop = (1.0f - t * t) * radius * 0.28f * normEnergy;
            float take = std::min(strip.height[uidx], scoop);
            if (take > 0.02f) {
                strip.height[uidx] -= take;
                displaced += take;
                changed = true;
            }
        }

        // Push 55% of displaced snow into soft side ridges
        if (displaced > 0.1f) {
            float ridgeAdd = displaced * 0.55f / 6.0f;
            for (int side : {-1, 1}) {
                for (int r = 1; r <= 3; ++r) {
                    int idx = center + side * (halfCells + r);
                    if (idx < 0 || idx >= static_cast<int>(strip.height.size())) continue;
                    auto uidx = static_cast<size_t>(idx);
                    if (!strip.visibleMask[uidx]) continue;
                    float falloff = (4.0f - static_cast<float>(r)) / 3.0f;
                    strip.height[uidx] = std::min(strip.maxDepth, strip.height[uidx] + ridgeAdd * falloff);
                }
            }

            // Spawn snow spray particles
            int puffs = Clamp(static_cast<int>(displaced * 0.9f * normEnergy), 4, 22);
            for (int p = 0; p < puffs; ++p) {
                SplashParticle sp;
                sp.x = localX + rng.Range(-radius * 0.6f, radius * 0.6f);
                sp.y = strip.SampleSurfaceY(sp.x) - 2.0f;
                sp.vx = rng.Range(-190.0f, 190.0f) * normEnergy;
                sp.vy = rng.Range(-280.0f, -65.0f) * normEnergy;
                sp.radius = rng.Range(1.8f, 4.6f);
                sp.life = 0.0f;
                sp.maxLife = rng.Range(0.28f, 0.72f);
                sp.opacity = rng.Range(0.65f, 0.95f);
                outSplash.push_back(sp);
            }
        }

        if (changed) strip.dirty = true;
    }
}

SnowHit SnowAccumulation::HitTest(float localX, float localY) const {
    SnowHit best;
    for (const auto& kv : strips_) {
        const SnowStrip& strip = kv.second;
        if (localX < strip.localX || localX > strip.localX + strip.width) continue;
        int idx = strip.XToCell(localX);
        if (idx < 0 || !strip.visibleMask[static_cast<size_t>(idx)]) continue;

        float h = strip.SampleHeight(localX);
        if (h < 3.5f) continue;

        float topY = strip.localY - h;
        // Careful: tightly match the visible snow contour without intruding onto taskbar/title-bar buttons
        if (localY >= topY - 1.5f && localY <= strip.localY - 1.0f) {
            if (!best.hit || h > best.depth) {
                best.hit = true;
                best.surfaceId = strip.surfaceId;
                best.surfaceY = topY;
                best.depth = h;
            }
        }
    }
    return best;
}

bool SnowAccumulation::TryLandFlake(float x, float y, float radius, float accumAmount, const std::vector<SurfaceSegment>&) {
    for (const auto& kv : strips_) {
        const SnowStrip& strip = kv.second;
        if (x < strip.localX || x > strip.localX + strip.width) continue;
        int idx = strip.XToCell(x);
        if (idx < 0 || !strip.visibleMask[static_cast<size_t>(idx)]) continue;

        float surfaceY = strip.localY - strip.height[static_cast<size_t>(idx)];
        if (y + radius * 0.5f >= surfaceY && y - radius <= strip.localY + 8.0f) {
            Deposit(strip.surfaceId, x, accumAmount, 2.2f);
            return true;
        }
    }
    return false;
}

const SnowStrip* SnowAccumulation::FindStrip(uint64_t surfaceId) const {
    auto it = strips_.find(surfaceId);
    return (it != strips_.end()) ? &it->second : nullptr;
}

SnowStrip* SnowAccumulation::FindMutableStrip(uint64_t surfaceId) {
    auto it = strips_.find(surfaceId);
    return (it != strips_.end()) ? &it->second : nullptr;
}

void SnowAccumulation::ExportTaskbar(float& outCellSize, std::vector<float>& outHeights) const {
    auto it = strips_.find(0);
    if (it == strips_.end()) {
        outCellSize = 4.0f;
        outHeights.clear();
        return;
    }
    outCellSize = it->second.cellSize;
    outHeights = it->second.height;
}

void SnowAccumulation::ImportTaskbar(float cellSize, const std::vector<float>& heights) {
    if (heights.empty()) return;
    pendingTaskbarCellSize_ = std::max(1.0f, cellSize);
    pendingTaskbarHeights_ = heights;
    hasPendingTaskbar_ = true;

    auto it = strips_.find(0);
    if (it != strips_.end()) {
        SnowStrip& strip = it->second;
        for (size_t i = 0; i < strip.height.size(); ++i) {
            float gx = static_cast<float>(i) * strip.cellSize;
            size_t srcIdx = static_cast<size_t>(Clamp(
                static_cast<int>(gx / pendingTaskbarCellSize_),
                0, static_cast<int>(heights.size()) - 1));
            strip.height[i] = Clamp(heights[srcIdx], 0.0f, strip.maxDepth);
        }
        strip.dirty = true;
        hasPendingTaskbar_ = false;
        pendingTaskbarHeights_.clear();
    }
}

float SnowAccumulation::TotalVolume() const {
    float vol = 0.0f;
    for (const auto& kv : strips_) {
        for (float h : kv.second.height) {
            vol += h * kv.second.cellSize;
        }
    }
    return vol;
}

} // namespace desktopsnow
