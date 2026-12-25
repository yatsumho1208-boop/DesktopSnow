#include "desktopsnow/snow/SnowParticlePool.hpp"
#include "desktopsnow/physics/Fireplace.hpp"
#include "desktopsnow/snow/SnowAccumulation.hpp"

#include <algorithm>
#include <cmath>

namespace desktopsnow {

SnowParticlePool::SnowParticlePool(uint64_t seed) : rng_(seed) {
    pool_.resize(kMaxCapacity);
}

void SnowParticlePool::Clear() {
    activeCount_ = 0;
    spawnAccum_ = 0.0f;
}

void SnowParticlePool::ResizeViewport(float width, float height, float scaleFactor) {
    width_ = std::max(100.0f, width);
    height_ = std::max(100.0f, height);
    scale_ = std::max(0.5f, scaleFactor);
}

void SnowParticlePool::SeedInitial(const Settings& settings, int targetCount) {
    Clear();
    if (!settings.display.enabled) return;

    int count = Clamp(targetCount, 0, static_cast<int>(kMaxCapacity));
    float windPx = settings.display.windStrength * 90.0f * scale_;
    for (int i = 0; i < count; ++i) {
        SpawnParticle(settings, true, windPx);
    }
}

void SnowParticlePool::SpawnParticle(const Settings& settings, bool randomY, float windPxPerSec) {
    if (activeCount_ >= kMaxCapacity) return;

    SnowParticle& p = pool_[activeCount_++];

    // Depth layer factor: 0 = distant tiny flake, 1 = close larger flake
    float depth = rng_.NextFloat01();
    float depthCurve = depth * depth;

    float baseRadius = Lerp(1.4f, 5.2f, depthCurve);
    p.radius = baseRadius * settings.display.snowflakeSize * scale_;
    p.mass = Lerp(0.35f, 1.8f, depthCurve);
    p.opacity = Lerp(0.38f, 0.96f, depth);
    p.shape = static_cast<uint8_t>(rng_.RangeInt(0, 3));
    p.rotation = rng_.Range(0.0f, kTwoPi);
    p.rotationSpeed = rng_.Range(-1.8f, 1.8f);
    p.phase = rng_.Range(0.0f, kTwoPi);
    p.wobbleFreq = rng_.Range(0.65f, 2.2f);
    p.wobbleAmp = rng_.Range(8.0f, 30.0f) * scale_ * Lerp(0.55f, 1.25f, depth);
    p.useGravity = false;
    p.depositMultiplier = 1.0f;

    float fallBase = Lerp(32.0f, 118.0f, depth);
    p.vy = fallBase * settings.display.fallingSpeed * scale_ * rng_.Range(0.85f, 1.18f);
    p.vx = windPxPerSec * Lerp(0.45f, 1.15f, depth) + rng_.Range(-12.0f, 12.0f) * scale_;

    if (randomY) {
        p.x = rng_.Range(0.0f, width_);
        p.y = rng_.Range(0.0f, height_);
    } else {
        // Spawn across top edge or upwind side edge so wind never leaves a bare triangle
        float windRatio = std::abs(windPxPerSec) * height_ / std::max(1.0f, width_ * p.vy + std::abs(windPxPerSec) * height_);
        if (std::abs(windPxPerSec) > 15.0f && rng_.NextFloat01() < std::min(0.45f, windRatio)) {
            p.x = (windPxPerSec > 0.0f) ? -p.radius * 2.0f : (width_ + p.radius * 2.0f);
            p.y = rng_.Range(0.0f, height_ * 0.85f);
        } else {
            p.x = rng_.Range(-10.0f, width_ + 10.0f);
            p.y = -p.radius * rng_.Range(1.5f, 5.0f);
        }
    }
    p.prevX = p.x;
    p.prevY = p.y;
    p.prevRotation = p.rotation;
}

void SnowParticlePool::InjectParticle(const SnowParticle& p) {
    if (activeCount_ >= kMaxCapacity) return;
    SnowParticle copy = p;
    copy.prevX = copy.x;
    copy.prevY = copy.y;
    copy.prevRotation = copy.rotation;
    pool_[activeCount_++] = copy;
}

void SnowParticlePool::InjectClump(float x, float y, float vx, float vy, float radius, float depositMult) {
    size_t idx = activeCount_;
    if (activeCount_ < kMaxCapacity) {
        ++activeCount_;
    } else {
        // Replace an ambient (non-gravity) particle if pool is at capacity so shed snow is always visible
        idx = 0;
        for (size_t i = 0; i < activeCount_; ++i) {
            if (!pool_[i].useGravity) {
                idx = i;
                break;
            }
        }
    }

    SnowParticle& p = pool_[idx];
    p.x = x;
    p.y = y;
    p.prevX = x;
    p.prevY = y;
    p.vx = vx;
    p.vy = vy;
    p.radius = Clamp(radius, 1.8f * scale_, 9.0f * scale_);
    p.rotation = rng_.Range(0.0f, kTwoPi);
    p.prevRotation = p.rotation;
    p.rotationSpeed = rng_.Range(-3.2f, 3.2f);
    p.mass = Clamp(p.radius / (3.0f * scale_), 0.6f, 3.0f);
    p.opacity = rng_.Range(0.82f, 0.98f);
    p.shape = 0; // Soft fluffy snow clump
    p.phase = rng_.Range(0.0f, kTwoPi);
    p.wobbleFreq = rng_.Range(1.4f, 2.8f);
    p.wobbleAmp = rng_.Range(4.0f, 12.0f) * scale_;
    p.useGravity = true;
    p.depositMultiplier = Clamp(depositMult, 1.0f, 6.0f);
}

void SnowParticlePool::RemoveAt(size_t index) {
    if (index >= activeCount_) return;
    --activeCount_;
    if (index < activeCount_) {
        pool_[index] = pool_[activeCount_];
    }
}

void SnowParticlePool::Update(
    float dt,
    float timeSec,
    const MonitorInfo& monitor,
    const Settings& settings,
    SnowAccumulation* accumulation,
    const std::vector<SurfaceSegment>& surfaces,
    std::vector<CrossMonitorParticle>& outTransfers,
    bool hasOverrideWind,
    float overrideWindStrength,
    const std::vector<Fireplace>* fireplaces) {

    width_ = static_cast<float>(monitor.Width());
    height_ = static_cast<float>(monitor.Height());
    scale_ = monitor.scaleFactor;

    const int maxAllowed = Clamp(
        settings.performance.lowResourceMode
            ? std::min(settings.performance.particleLimit, 160)
            : settings.performance.particleLimit,
        10, static_cast<int>(kMaxCapacity));

    const float targetDensityCount = std::min(
        static_cast<float>(maxAllowed),
        static_cast<float>(maxAllowed) * Clamp(settings.display.snowfallDensity, 0.05f, 3.0f) * 0.65f);

    // Random shifting wind direction (uses shared Application wind when supplied)
    float effWind = settings.display.windStrength;
    if (hasOverrideWind) {
        effWind = overrideWindStrength;
    } else if (settings.display.randomWind) {
        randomWindTimer_ -= dt;
        if (randomWindTimer_ <= 0.0f) {
            randomWindTarget_ = rng_.Range(-1.0f, 1.0f);
            randomWindTimer_ = rng_.Range(5.0f, 14.0f);
        }
        randomWindDir_ += (randomWindTarget_ - randomWindDir_) * std::min(1.0f, dt * 0.35f);
        effWind = randomWindDir_ * std::max(0.25f, std::abs(settings.display.windStrength));
    }

    // Layered-sine wind gusts for organic non-uniform snowfall
    const float gust = 0.72f + 0.28f * std::sin(timeSec * 0.37f) + 0.16f * std::sin(timeSec * 0.89f + 1.3f);
    const float windPxPerSec = effWind * 90.0f * scale_ * gust;

    // Gentle spawning rate proportional to deficit
    if (settings.display.enabled && activeCount_ < static_cast<size_t>(maxAllowed)) {
        float avgFall = 72.0f * settings.display.fallingSpeed * scale_;
        float naturalRate = (targetDensityCount * avgFall) / std::max(100.0f, height_);
        if (static_cast<float>(activeCount_) < targetDensityCount * 0.85f) {
            naturalRate *= 1.8f;
        }
        spawnAccum_ += naturalRate * dt;
        int toSpawn = static_cast<int>(spawnAccum_);
        spawnAccum_ -= static_cast<float>(toSpawn);
        toSpawn = std::min(toSpawn, 18);
        for (int i = 0; i < toSpawn && activeCount_ < static_cast<size_t>(maxAllowed); ++i) {
            SpawnParticle(settings, false, windPxPerSec);
        }
    }

    const float accumBase = settings.accumulation.enabled
        ? settings.accumulation.accumulationSpeed * 1.35f * scale_
        : 0.0f;

    size_t i = 0;
    while (i < activeCount_) {
        SnowParticle& p = pool_[i];
        p.prevX = p.x;
        p.prevY = p.y;
        p.prevRotation = p.rotation;

        // Gravity-driven falling snow clumps shed from minimized/closed/shrunk windows
        if (p.useGravity) {
            p.vy = std::min(650.0f * scale_, p.vy + settings.physics.gravity * 0.55f * scale_ * dt);
            p.vx *= std::max(0.0f, 1.0f - 0.9f * dt);
            float flutter = std::sin(timeSec * p.wobbleFreq + p.phase) * p.wobbleAmp * 0.2f;
            p.x += (p.vx + flutter) * dt;
            p.y += p.vy * dt;
            p.rotation += p.rotationSpeed * dt;
        } else {
            // Smooth wind tracking + individual sinusoidal flutter
            float targetVx = windPxPerSec * Lerp(0.55f, 1.15f, Clamp(p.mass * 0.55f, 0.0f, 1.0f));
            p.vx += (targetVx - p.vx) * std::min(1.0f, dt * 1.4f);

            float flutter = std::sin(timeSec * p.wobbleFreq + p.phase) * p.wobbleAmp;
            p.x += (p.vx + flutter) * dt;
            p.y += p.vy * dt;
            p.rotation += p.rotationSpeed * dt;
        }

        // Evaporate snowflakes drifting inside any fireplace's warm aura
        if (fireplaces && !fireplaces->empty()) {
            bool melted = false;
            for (const auto& fp : *fireplaces) {
                float auraR = fp.heatRadius * 0.78f;
                float dx = p.x - fp.pos.x;
                float dy = p.y - fp.pos.y;
                if (dx * dx + dy * dy <= auraR * auraR) {
                    p.opacity -= dt * 3.5f;
                    p.radius = std::max(0.5f, p.radius * (1.0f - dt * 1.8f));
                    if (p.opacity <= 0.05f) {
                        melted = true;
                        break;
                    }
                }
            }
            if (melted) {
                RemoveAt(i);
                continue;
            }
        }

        // Check surface landing (only if flake has entered visible screen)
        if (accumulation && settings.accumulation.enabled && p.y > 4.0f) {
            // Scale accumulation slightly by flake radius so bigger flakes/clumps add more snow
            float amount = accumBase * Clamp(p.radius / (2.8f * scale_), 0.45f, 1.85f) * p.depositMultiplier;
            if (accumulation->TryLandFlake(p.x, p.y, p.radius, amount, surfaces)) {
                RemoveAt(i);
                continue;
            }
        }

        // Prevent falling snow from crossing into the side borders of windowed applications
        bool blockedInsideWindow = false;
        for (const auto& seg : surfaces) {
            if (seg.kind != SurfaceKind::WindowTop || seg.windowWidth < 40.0f || seg.windowHeight < 24.0f) continue;
            float wl = seg.windowLeft;
            float wr = seg.windowLeft + seg.windowWidth;
            float wt = seg.windowTop;
            float wb = seg.windowTop + seg.windowHeight;
            if (p.y > wt + 2.0f && p.y < wb && p.x + p.radius > wl && p.x - p.radius < wr) {
                if (p.prevX <= wl + p.radius + 2.0f) {
                    p.x = wl - p.radius;
                    p.vx = std::min(p.vx, -4.0f * scale_);
                } else if (p.prevX >= wr - p.radius - 2.0f) {
                    p.x = wr + p.radius;
                    p.vx = std::max(p.vx, 4.0f * scale_);
                } else {
                    // Flake ended up deep inside a window interior (e.g., initial seed) — remove cleanly
                    blockedInsideWindow = true;
                    break;
                }
            }
        }
        if (blockedInsideWindow) {
            RemoveAt(i);
            continue;
        }

        // Cross-monitor horizontal exit
        const float margin = p.radius * 3.0f + 16.0f;
        if (p.x < -margin || p.x > width_ + margin) {
            CrossMonitorParticle tr;
            tr.globalX = static_cast<float>(monitor.bounds.left) + p.x;
            tr.globalY = static_cast<float>(monitor.bounds.top) + p.y;
            tr.vx = p.vx;
            tr.vy = p.vy;
            tr.radius = p.radius;
            tr.rotation = p.rotation;
            tr.rotationSpeed = p.rotationSpeed;
            tr.mass = p.mass;
            tr.opacity = p.opacity;
            tr.shape = p.shape;
            tr.phase = p.phase;
            tr.wobbleFreq = p.wobbleFreq;
            tr.wobbleAmp = p.wobbleAmp;
            outTransfers.push_back(tr);
            RemoveAt(i);
            continue;
        }

        // Bottom exit
        if (p.y > height_ + margin) {
            RemoveAt(i);
            continue;
        }

        ++i;
    }
}

} // namespace desktopsnow
