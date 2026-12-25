#include "desktopsnow/application/MonitorSimulation.hpp"
#include "desktopsnow/core/Logger.hpp"
#include "desktopsnow/rendering/D3DDeviceContext.hpp"
#include "desktopsnow/windows/SurfaceExtractor.hpp"

#include <cstdio>

namespace desktopsnow {

namespace {
double NowSec() {
    static LARGE_INTEGER freq = []() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) / static_cast<double>(freq.QuadPart);
}
} // namespace

bool MonitorSimulation::Initialize(
    HINSTANCE hInstance,
    const MonitorInfo& monitor,
    D3DDeviceContext& device,
    const Settings& settings,
    uint64_t seed) {

    monitor_ = monitor;
    settingsRef_ = &settings;
    particles_ = SnowParticlePool(seed);
    physics_ = PhysicsWorld(seed ^ 0xA5A5A5A5ULL);

    particles_.ResizeViewport(static_cast<float>(monitor.Width()), static_cast<float>(monitor.Height()), monitor.scaleFactor);

    if (!overlay_.Create(hInstance, monitor, device)) {
        return false;
    }

    if (!renderer_.Initialize(device, overlay_.D2DContext(), monitor.scaleFactor)) {
        overlay_.Destroy();
        return false;
    }

    WireInputCallbacks();

    int seedCount = static_cast<int>(settings.performance.particleLimit * 0.45f * settings.display.snowfallDensity);
    particles_.SeedInitial(settings, seedCount);

    enabled_ = settings.IsMonitorEnabled(monitor.deviceName);
    suppressed_ = false;
    overlay_.SetVisible(enabled_ && !suppressed_);

    char buf[256];
    std::snprintf(buf, sizeof(buf),
        "MonitorSimulation initialized: %s (%dx%d at %d,%d, %s, DPI=%u, primary=%d)",
        WideToUtf8(monitor.deviceName).c_str(),
        monitor.Width(), monitor.Height(),
        monitor.bounds.left, monitor.bounds.top,
        monitor.isPortrait ? "Portrait" : "Landscape",
        monitor.dpiX, monitor.isPrimary ? 1 : 0);
    LogInfo(buf);
    return true;
}

void MonitorSimulation::Shutdown() {
    renderer_.ReleaseResources();
    overlay_.Destroy();
}

bool MonitorSimulation::RecreateGraphics(D3DDeviceContext& device) {
    renderer_.ReleaseResources();
    if (!overlay_.Resize(monitor_, device)) return false;
    return renderer_.Initialize(device, overlay_.D2DContext(), monitor_.scaleFactor);
}

void MonitorSimulation::UpdateMonitorInfo(const MonitorInfo& monitor, D3DDeviceContext& device) {
    monitor_ = monitor;
    particles_.ResizeViewport(static_cast<float>(monitor.Width()), static_cast<float>(monitor.Height()), monitor.scaleFactor);
    RecreateGraphics(device);
}

void MonitorSimulation::WireInputCallbacks() {
    OverlayMouseCallbacks cb;
    cb.onLeftDown = [this](Vec2 pt, bool shift) {
        if (!settingsRef_) return;
        lastMoveTime_ = NowSec();
        input_.OnLeftDown(pt, shift, monitor_.scaleFactor, physics_, accumulation_, *settingsRef_);
    };
    cb.onRightDown = [this](Vec2 pt) {
        lastMoveTime_ = NowSec();
        input_.OnRightDown(pt, monitor_.scaleFactor, physics_);
    };
    cb.onMouseMove = [this](Vec2 pt) {
        if (!settingsRef_) return;
        double now = NowSec();
        float dt = static_cast<float>(Clamp(now - lastMoveTime_, 0.004, 0.05));
        lastMoveTime_ = now;
        input_.OnMouseMove(pt, dt, monitor_.scaleFactor, physics_, accumulation_, *settingsRef_);
    };
    cb.onLeftUp = [this](Vec2 pt) {
        if (!settingsRef_) return;
        input_.OnLeftUp(pt, monitor_.scaleFactor, physics_, accumulation_, *settingsRef_);
        overlay_.SetClickThrough(!input_.IsInteractive());
    };
    cb.onRightUp = [this](Vec2 pt) {
        if (!settingsRef_) return;
        input_.OnRightUp(pt, monitor_.scaleFactor, physics_, *settingsRef_);
        overlay_.SetClickThrough(!input_.IsInteractive());
    };
    cb.onCancel = [this]() {
        input_.Cancel(physics_);
        overlay_.SetClickThrough(true);
    };
    overlay_.SetCallbacks(std::move(cb));
}

void MonitorSimulation::UpdateSurfaces(
    const std::vector<TrackedWindow>& orderedWindows,
    const std::vector<TrackedWindow>& taskbars,
    const Settings& settings) {

    settingsRef_ = &settings;
    surfaces_ = ExtractMonitorSurfaces(monitor_, orderedWindows, taskbars);

    std::vector<FallingSnowClump> falling;
    accumulation_.SyncSurfaces(surfaces_, monitor_.scaleFactor, settings.accumulation, &falling);

    // Turn snow from minimized, closed, or shrunk windows into falling gravity-driven clumps
    if (!falling.empty()) {
        Rng rng(static_cast<uint64_t>(GetTickCount64()) ^ reinterpret_cast<uintptr_t>(this));
        for (const auto& c : falling) {
            float radius = Clamp((2.4f + c.depth * 0.22f) * monitor_.scaleFactor, 2.2f * monitor_.scaleFactor, 8.0f * monitor_.scaleFactor);
            float vx = Clamp(c.vxHint + rng.Range(-28.0f, 28.0f) * monitor_.scaleFactor, -180.0f * monitor_.scaleFactor, 180.0f * monitor_.scaleFactor);
            float vy = Clamp(c.vyHint + rng.Range(8.0f, 45.0f) * monitor_.scaleFactor, -60.0f * monitor_.scaleFactor, 160.0f * monitor_.scaleFactor);
            float depositMult = Clamp(1.2f + c.depth * 0.14f, 1.2f, 5.0f);
            particles_.InjectClump(c.x, c.y, vx, vy, radius, depositMult);
        }
        // Subtle puff at middle of shed snow for extra liveliness
        const auto& mid = falling[falling.size() / 2];
        physics_.SpawnBurst(Vec2{mid.x, mid.y}, 110.0f, std::min<int>(10, static_cast<int>(falling.size() / 2) + 2), 2.5f * monitor_.scaleFactor);
    }

    physics_.TrackSurfaceDeltas(surfaces_);
}

void MonitorSimulation::SetSuppressedAndEnabled(bool enabled, bool suppressed) {
    enabled_ = enabled;
    suppressed_ = suppressed;
    bool active = enabled_ && !suppressed_;
    if (!active && input_.WantsCapture()) {
        input_.Cancel(physics_);
    }
    overlay_.SetVisible(active);
}

void MonitorSimulation::UpdateHover(Vec2 globalCursor, bool anyMouseDown) {
    if (!IsActive()) {
        overlay_.SetClickThrough(true);
        return;
    }

    Vec2 local = monitor_.GlobalToLocal(globalCursor.x, globalCursor.y);
    bool onMonitor = (local.x >= 0.0f && local.x < static_cast<float>(monitor_.Width()) &&
                      local.y >= 0.0f && local.y < static_cast<float>(monitor_.Height()));

    // Always keep the Windows taskbar region 100% click-through when idle.
    if (input_.State() == InteractionState::Idle && monitor_.workArea.bottom < monitor_.bounds.bottom) {
        float taskbarTop = static_cast<float>(monitor_.workArea.bottom - monitor_.bounds.top);
        if (local.y >= taskbarTop - 1.0f) {
            overlay_.SetClickThrough(true);
            return;
        }
    }

    bool interactive = input_.UpdateHover(
        local, onMonitor, anyMouseDown, monitor_.scaleFactor, physics_, accumulation_,
        settingsRef_ && settingsRef_->accumulation.shovelMode);
    overlay_.SetClickThrough(!interactive);
}

void MonitorSimulation::FixedUpdate(
    float dt,
    float timeSec,
    const Settings& settings,
    float effectiveWindStrength,
    const PhysicsWorld::TransferPredicate& canTransferTo,
    std::vector<CrossMonitorParticle>& outParticles,
    std::vector<CrossMonitorBall>& outBalls) {

    settingsRef_ = &settings;
    if (!IsActive()) return;

    particles_.Update(dt, timeSec, monitor_, settings, &accumulation_, surfaces_, outParticles, true, effectiveWindStrength, &physics_.Fireplaces());

    if (settings.accumulation.enabled) {
        accumulation_.RelaxStep(dt);
    }

    std::vector<ShatteredSnowClump> clumps;
    physics_.Step(dt, monitor_, settings, &accumulation_, surfaces_, canTransferTo, outBalls, &clumps);
    for (const auto& c : clumps) {
        particles_.InjectClump(c.x, c.y, c.vx, c.vy, c.radius, c.depositMultiplier);
    }
}

HRESULT MonitorSimulation::Render(const Settings& settings, float interpAlpha) {
    if (!IsActive()) return S_OK;
    if (!overlay_.BeginFrame()) return S_OK;

    renderer_.Render(
        overlay_.D2DContext(),
        monitor_,
        settings,
        particles_,
        accumulation_,
        physics_,
        input_,
        interpAlpha);

    return overlay_.EndFrameAndPresent(false);
}

void MonitorSimulation::ClearSnow() {
    accumulation_.Clear();
}

void MonitorSimulation::ClearBalls() {
    input_.Cancel(physics_);
    physics_.Clear();
}

void MonitorSimulation::AddFireplaceAtCursorOrCenter(Vec2 globalCursor, bool preferCursor, const Settings& settings) {
    const float w = static_cast<float>(monitor_.Width());
    const float scale = monitor_.scaleFactor;
    float floorY = (monitor_.workArea.bottom < monitor_.bounds.bottom)
        ? static_cast<float>(monitor_.workArea.bottom - monitor_.bounds.top)
        : static_cast<float>(monitor_.Height() - 2);

    Vec2 pos{w * 0.5f, floorY - 28.0f * scale};
    if (preferCursor) {
        Vec2 local = monitor_.GlobalToLocal(globalCursor.x, globalCursor.y);
        pos.x = Clamp(local.x, 40.0f * scale, std::max(40.0f * scale, w - 40.0f * scale));
        pos.y = std::min(local.y, floorY - 28.0f * scale);
    }
    physics_.SpawnFireplace(pos, settings.accumulation.fireplaceHeatRadius, scale);
}

void MonitorSimulation::ClearFireplaces() {
    input_.Cancel(physics_);
    physics_.ClearFireplaces();
}

void MonitorSimulation::ResetAll(const Settings& settings) {
    ClearSnow();
    ClearBalls();
    ClearFireplaces();
    int seedCount = static_cast<int>(settings.performance.particleLimit * 0.45f * settings.display.snowfallDensity);
    particles_.SeedInitial(settings, seedCount);
}

void MonitorSimulation::InjectParticle(const CrossMonitorParticle& cp) {
    if (!IsActive()) return;
    Vec2 local = monitor_.GlobalToLocal(cp.globalX, cp.globalY);
    if (local.y < -20.0f || local.y > static_cast<float>(monitor_.Height()) + 20.0f) return;

    SnowParticle p;
    p.x = Clamp(local.x, 1.0f, static_cast<float>(monitor_.Width()) - 1.0f);
    p.y = local.y;
    p.vx = cp.vx;
    p.vy = cp.vy;
    p.radius = cp.radius;
    p.rotation = cp.rotation;
    p.rotationSpeed = cp.rotationSpeed;
    p.mass = cp.mass;
    p.opacity = cp.opacity;
    p.shape = cp.shape;
    p.phase = cp.phase;
    p.wobbleFreq = cp.wobbleFreq;
    p.wobbleAmp = cp.wobbleAmp;
    particles_.InjectParticle(p);
}

void MonitorSimulation::InjectBall(const CrossMonitorBall& cb) {
    if (!IsActive()) return;
    Vec2 local = monitor_.GlobalToLocal(cb.globalX, cb.globalY);
    const float w = static_cast<float>(monitor_.Width());
    const float h = static_cast<float>(monitor_.Height());
    // Place smoothly just inside the entry edge while preserving velocity and vertical position
    if (cb.radius < w * 0.48f) {
        if (local.x < cb.radius) {
            local.x = std::min(w * 0.5f, std::max(cb.radius * 0.6f, local.x));
        } else if (local.x > w - cb.radius) {
            local.x = std::max(w * 0.5f, std::min(w - cb.radius * 0.6f, local.x));
        }
    }
    if (cb.radius < h * 0.48f) {
        local.y = Clamp(local.y, cb.radius + 2.0f, h - cb.radius - 2.0f);
    }

    uint64_t id = physics_.SpawnSnowball(local, cb.radius, Vec2{cb.vx, cb.vy}, monitor_.scaleFactor, 0, cb.speckleSeed);
    if (auto* b = physics_.FindSnowball(id)) {
        b->angle = cb.angle;
        b->prevAngle = cb.angle;
        b->angularVel = cb.angularVel;
    }
}

bool MonitorSimulation::TryExtractDraggedBall(InputController::DragTransferState& outState) {
    if (!input_.ExtractDraggedBall(physics_, outState)) {
        return false;
    }
    // Ball is already detached from InputController, so WM_CAPTURECHANGED won't cancel it
    overlay_.EndExternalCapture();
    return true;
}

void MonitorSimulation::AdoptDraggedBall(const InputController::DragTransferState& state, Vec2 globalCursor) {
    Vec2 local = monitor_.GlobalToLocal(globalCursor.x, globalCursor.y);
    local.x = Clamp(local.x, 0.0f, static_cast<float>(monitor_.Width()));
    local.y = Clamp(local.y, 0.0f, static_cast<float>(monitor_.Height()));

    if (state.isFireplace) {
        uint64_t id = physics_.SpawnFireplace(local, state.heatRadius, monitor_.scaleFactor);
        input_.AdoptDraggedFireplace(id, local, physics_);
        overlay_.BeginExternalCapture();
        return;
    }

    uint64_t id = physics_.SpawnSnowball(local, state.radius, Vec2{}, monitor_.scaleFactor, 0, state.speckleSeed);
    if (auto* b = physics_.FindSnowball(id)) {
        b->angle = state.angle;
        b->prevAngle = state.angle;
    }
    input_.AdoptDraggedBall(id, state.state, local, state.vel, physics_);
    overlay_.BeginExternalCapture();
}

void MonitorSimulation::ExportScene(SavedMonitorScene& out) const {
    out.deviceName = monitor_.deviceName;
    accumulation_.ExportTaskbar(out.taskbarCellSize, out.taskbarHeights);
    physics_.ExportState(out.snowballs, out.snowmen, out.fireplaces);
}

void MonitorSimulation::ImportScene(const SavedMonitorScene& scene) {
    if (!scene.taskbarHeights.empty()) {
        accumulation_.ImportTaskbar(scene.taskbarCellSize, scene.taskbarHeights);
    }
    if (!scene.snowballs.empty() || !scene.fireplaces.empty()) {
        physics_.ImportState(scene.snowballs, scene.snowmen, scene.fireplaces, monitor_.scaleFactor);
    }
}

} // namespace desktopsnow
