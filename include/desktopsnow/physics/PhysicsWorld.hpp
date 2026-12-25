#pragma once

#include "desktopsnow/core/Math.hpp"
#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/physics/Fireplace.hpp"
#include "desktopsnow/physics/Snowball.hpp"
#include "desktopsnow/physics/SpatialGrid.hpp"
#include "desktopsnow/settings/Settings.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace desktopsnow {

class SnowAccumulation;

struct ShatteredSnowClump {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 3.0f;
    float depositMultiplier = 2.0f;
};

class PhysicsWorld {
public:
    static constexpr float kFixedDt = 1.0f / 60.0f;
    static constexpr float kAirDrag = 0.28f;

    explicit PhysicsWorld(uint64_t seed = 0x5A0BA11ULL);

    void Clear();

    uint64_t SpawnSnowball(Vec2 pos, float radius, Vec2 vel = {}, float scaleFactor = 1.0f, uint64_t forcedId = 0, uint32_t speckleSeed = 0);
    bool RemoveSnowball(uint64_t id);

    Snowball* FindSnowball(uint64_t id);
    const Snowball* FindSnowball(uint64_t id) const;

    Snowball* HitTestSnowball(float x, float y, float scaleFactor = 1.0f);
    const Snowball* HitTestSnowball(float x, float y, float scaleFactor = 1.0f) const;

    // Placeable desktop fireplaces (melt snow, shrink snowballs, evaporate flakes)
    uint64_t SpawnFireplace(Vec2 pos, float heatRadius, float scaleFactor = 1.0f, uint64_t forcedId = 0);
    bool RemoveFireplace(uint64_t id);
    void ClearFireplaces();
    Fireplace* FindFireplace(uint64_t id);
    const Fireplace* FindFireplace(uint64_t id) const;
    Fireplace* HitTestFireplace(float x, float y, float scaleFactor = 1.0f);
    const Fireplace* HitTestFireplace(float x, float y, float scaleFactor = 1.0f) const;
    Fireplace* HitTestFireplaceCloseButton(float x, float y, float scaleFactor = 1.0f);
    const Fireplace* HitTestFireplaceCloseButton(float x, float y, float scaleFactor = 1.0f) const;

    using TransferPredicate = std::function<bool(float globalX, float globalY)>;

    void Step(
        float dt,
        const MonitorInfo& monitor,
        const Settings& settings,
        SnowAccumulation* accumulation,
        const std::vector<SurfaceSegment>& surfaces,
        const TransferPredicate& canTransferTo,
        std::vector<CrossMonitorBall>& outTransfers,
        std::vector<ShatteredSnowClump>* outClumps = nullptr);

    // Keeps balls resting on moving windows attached to the window's delta.
    void TrackSurfaceDeltas(const std::vector<SurfaceSegment>& surfaces);

    // Predicts parabolic trajectory with exact same gravity and air drag equations.
    static std::vector<Vec2> PredictTrajectory(
        Vec2 startPos,
        Vec2 launchVel,
        const PhysicsSettings& physics,
        int numPoints = 18,
        float dtStep = 0.045f);

    const std::vector<Snowball>& Snowballs() const { return snowballs_; }
    std::vector<Snowball>& MutableSnowballs() { return snowballs_; }

    const std::vector<Snowman>& Snowmen() const { return snowmen_; }
    const std::vector<SplashParticle>& SplashParticles() const { return splash_; }
    const std::vector<Fireplace>& Fireplaces() const { return fireplaces_; }
    std::vector<Fireplace>& MutableFireplaces() { return fireplaces_; }
    const std::vector<EmberParticle>& Embers() const { return embers_; }

    void SpawnBurst(Vec2 pos, float speed, int count, float radiusBase = 3.0f);

    // Persistence helpers
    void ExportState(std::vector<SavedSnowball>& outBalls, std::vector<SavedSnowman>& outMen, std::vector<SavedFireplace>& outFireplaces) const;
    void ImportState(const std::vector<SavedSnowball>& balls, const std::vector<SavedSnowman>& men, const std::vector<SavedFireplace>& fireplaces, float scaleFactor);

private:
    void ResolveSurfaceCollisions(
        float dt,
        const MonitorInfo& monitor,
        const Settings& settings,
        SnowAccumulation* accumulation,
        const std::vector<SurfaceSegment>& surfaces,
        const TransferPredicate& canTransferTo,
        std::vector<CrossMonitorBall>& outTransfers,
        std::vector<ShatteredSnowClump>* outClumps,
        std::vector<uint64_t>& toRemove);

    void ResolveBallCollisions(
        const Settings& settings,
        float scaleFactor,
        std::vector<ShatteredSnowClump>* outClumps,
        std::vector<uint64_t>& toRemove);

    void EmitShatterClumps(
        Vec2 pos,
        Vec2 reboundNormal,
        float ballRadius,
        float impactSpeed,
        float volumeFraction,
        float scale,
        std::vector<ShatteredSnowClump>* outClumps);

    void UpdateSnowmen(float dt, const PhysicsSettings& physics);
    void UpdateFireplaces(float dt, const MonitorInfo& monitor, const Settings& settings, SnowAccumulation* accumulation, const std::vector<SurfaceSegment>& surfaces);
    void UpdateSplash(float dt, float gravity);

    std::vector<Snowball> snowballs_;
    std::vector<Snowman> snowmen_;
    std::vector<Fireplace> fireplaces_;
    std::vector<EmberParticle> embers_;
    std::vector<SplashParticle> splash_;
    SpatialGrid grid_{96.0f};
    std::vector<uint32_t> queryBuf_;
    std::unordered_map<uint64_t, Vec2> prevSurfacePos_;

    uint64_t nextBallId_ = 1;
    uint64_t nextSnowmanId_ = 1;
    uint64_t nextFireplaceId_ = 1;
    Rng rng_;
};

} // namespace desktopsnow
