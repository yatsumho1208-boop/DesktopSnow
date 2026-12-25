#pragma once

#include "desktopsnow/core/Math.hpp"
#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/settings/Settings.hpp"

#include <vector>

namespace desktopsnow {

struct SnowParticle {
    float x = 0.0f;
    float y = 0.0f;
    float prevX = 0.0f;
    float prevY = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 2.0f;
    float rotation = 0.0f;
    float prevRotation = 0.0f;
    float rotationSpeed = 0.0f;
    float mass = 1.0f;
    float opacity = 0.85f;
    uint8_t shape = 0; // 0..3 sprite index
    float phase = 0.0f;
    float wobbleFreq = 1.2f;
    float wobbleAmp = 14.0f;
    bool useGravity = false;       // True for snow clumps shed from minimized/closed/shrunk windows
    float depositMultiplier = 1.0f;
};

class SnowAccumulation;
struct Fireplace;

class SnowParticlePool {
public:
    static constexpr size_t kMaxCapacity = 1500;

    explicit SnowParticlePool(uint64_t seed = 0xC0FFEE1234ULL);

    void Clear();
    void ResizeViewport(float width, float height, float scaleFactor);

    // Pre-populates flakes naturally across the screen on startup.
    void SeedInitial(const Settings& settings, int targetCount);

    // Advances particle simulation, deposits flakes on accumulation surfaces,
    // and emits particles exiting left/right boundaries into outTransfers.
    void Update(
        float dt,
        float timeSec,
        const MonitorInfo& monitor,
        const Settings& settings,
        SnowAccumulation* accumulation,
        const std::vector<SurfaceSegment>& surfaces,
        std::vector<CrossMonitorParticle>& outTransfers,
        bool hasOverrideWind = false,
        float overrideWindStrength = 0.0f,
        const std::vector<Fireplace>* fireplaces = nullptr);

    void InjectParticle(const SnowParticle& p);
    // Injects a gravity-driven falling snow clump (replaces oldest ambient flake if pool is full).
    void InjectClump(float x, float y, float vx, float vy, float radius, float depositMult);

    const std::vector<SnowParticle>& Particles() const { return pool_; }
    size_t ActiveCount() const { return activeCount_; }

private:
    void SpawnParticle(const Settings& settings, bool randomY, float windPxPerSec);
    void RemoveAt(size_t index);

    std::vector<SnowParticle> pool_;
    size_t activeCount_ = 0;
    float width_ = 1920.0f;
    float height_ = 1080.0f;
    float scale_ = 1.0f;
    float spawnAccum_ = 0.0f;
    float randomWindDir_ = 0.35f;
    float randomWindTarget_ = 0.35f;
    float randomWindTimer_ = 0.0f;
    Rng rng_;
};

} // namespace desktopsnow
