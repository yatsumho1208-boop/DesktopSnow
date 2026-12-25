#pragma once

#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/input/InputController.hpp"
#include "desktopsnow/physics/PhysicsWorld.hpp"
#include "desktopsnow/rendering/MonitorRenderer.hpp"
#include "desktopsnow/rendering/OverlayWindow.hpp"
#include "desktopsnow/settings/Settings.hpp"
#include "desktopsnow/snow/SnowAccumulation.hpp"
#include "desktopsnow/snow/SnowParticlePool.hpp"

#include <vector>

namespace desktopsnow {

class D3DDeviceContext;

class MonitorSimulation {
public:
    MonitorSimulation() = default;
    ~MonitorSimulation() = default;

    MonitorSimulation(const MonitorSimulation&) = delete;
    MonitorSimulation& operator=(const MonitorSimulation&) = delete;

    bool Initialize(HINSTANCE hInstance, const MonitorInfo& monitor, D3DDeviceContext& device, const Settings& settings, uint64_t seed);
    void Shutdown();
    bool RecreateGraphics(D3DDeviceContext& device);

    void UpdateMonitorInfo(const MonitorInfo& monitor, D3DDeviceContext& device);
    void UpdateSurfaces(const std::vector<TrackedWindow>& orderedWindows, const std::vector<TrackedWindow>& taskbars, const Settings& settings);
    void SetSuppressedAndEnabled(bool enabled, bool suppressed);

    bool IsActive() const { return enabled_ && !suppressed_; }
    bool IsSuppressed() const { return suppressed_; }
    bool IsEnabled() const { return enabled_; }

    void UpdateHover(Vec2 globalCursor, bool anyMouseDown);

    void FixedUpdate(
        float dt,
        float timeSec,
        const Settings& settings,
        float effectiveWindStrength,
        const PhysicsWorld::TransferPredicate& canTransferTo,
        std::vector<CrossMonitorParticle>& outParticles,
        std::vector<CrossMonitorBall>& outBalls);

    HRESULT Render(const Settings& settings, float interpAlpha);

    void ClearSnow();
    void ClearBalls();
    void AddFireplaceAtCursorOrCenter(Vec2 globalCursor, bool preferCursor, const Settings& settings);
    void ClearFireplaces();
    void ResetAll(const Settings& settings);

    void InjectParticle(const CrossMonitorParticle& p);
    void InjectBall(const CrossMonitorBall& b);

    bool IsDraggingBall() const { return input_.IsDraggingBall() || input_.IsDraggingFireplace(); }
    bool TryExtractDraggedBall(InputController::DragTransferState& outState);
    void AdoptDraggedBall(const InputController::DragTransferState& state, Vec2 globalCursor);

    void ExportScene(SavedMonitorScene& out) const;
    void ImportScene(const SavedMonitorScene& scene);

    void SetExitShovelCallback(std::function<void()> cb) { onExitShovel_ = std::move(cb); }

    const MonitorInfo& Monitor() const { return monitor_; }
    size_t ParticleCount() const { return particles_.ActiveCount(); }
    size_t SnowballCount() const { return physics_.Snowballs().size(); }
    size_t SnowmanCount() const { return physics_.Snowmen().size(); }
    size_t FireplaceCount() const { return physics_.Fireplaces().size(); }
    size_t SurfaceCount() const { return surfaces_.size(); }

private:
    void WireInputCallbacks();

    MonitorInfo monitor_{};
    SnowParticlePool particles_{};
    SnowAccumulation accumulation_{};
    PhysicsWorld physics_{};
    InputController input_{};
    OverlayWindow overlay_{};
    MonitorRenderer renderer_{};

    std::vector<SurfaceSegment> surfaces_;
    const Settings* settingsRef_ = nullptr;
    std::function<void()> onExitShovel_;
    bool enabled_ = true;
    bool suppressed_ = false;
    double lastMoveTime_ = 0.0;
};

} // namespace desktopsnow
