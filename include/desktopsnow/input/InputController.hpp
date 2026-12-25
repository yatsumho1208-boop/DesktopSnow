#pragma once

#include "desktopsnow/core/Math.hpp"
#include "desktopsnow/settings/Settings.hpp"

#include <cstdint>
#include <vector>

namespace desktopsnow {

class PhysicsWorld;
class SnowAccumulation;

enum class InteractionState : uint8_t {
    Idle = 0,
    CollectingRoll = 1,
    DraggingBall = 2,
    AimingThrow = 3,
    Shoveling = 4,
    DraggingFireplace = 5
};

class InputController {
public:
    InputController() = default;

    // Evaluates whether cursor hovers over interactive snow or snowballs.
    // Never claims interactivity when a foreign mouse drag is already in progress.
    bool UpdateHover(
        Vec2 localCursor,
        bool cursorOnMonitor,
        bool anyMouseButtonDown,
        float scaleFactor,
        const PhysicsWorld& physics,
        const SnowAccumulation& accumulation,
        bool shovelMode = false);

    void OnLeftDown(
        Vec2 localCursor,
        bool shiftHeld,
        float scaleFactor,
        PhysicsWorld& physics,
        SnowAccumulation& accumulation,
        const Settings& settings);

    void OnRightDown(
        Vec2 localCursor,
        float scaleFactor,
        PhysicsWorld& physics);

    void OnMouseMove(
        Vec2 localCursor,
        float dt,
        float scaleFactor,
        PhysicsWorld& physics,
        SnowAccumulation& accumulation,
        const Settings& settings);

    void OnLeftUp(
        Vec2 localCursor,
        float scaleFactor,
        PhysicsWorld& physics,
        const SnowAccumulation& accumulation,
        const Settings& settings);

    void OnRightUp(
        Vec2 localCursor,
        float scaleFactor,
        PhysicsWorld& physics,
        const Settings& settings);

    void Cancel(PhysicsWorld& physics);

    InteractionState State() const { return state_; }
    bool IsInteractive() const { return state_ != InteractionState::Idle || hoveredBallId_ != 0 || hoveredSnow_; }
    bool WantsCapture() const { return state_ != InteractionState::Idle; }

    uint64_t HoveredBallId() const { return hoveredBallId_; }
    uint64_t ActiveBallId() const { return activeBallId_; }
    uint64_t HoveredFireplaceId() const { return hoveredFireplaceId_; }
    uint64_t ActiveFireplaceId() const { return activeFireplaceId_; }
    uint64_t HoveredCloseFireplaceId() const { return hoveredCloseFireplaceId_; }
    bool IsHoveringSnow() const { return hoveredSnow_; }

    Vec2 AimLaunchVelocity(const Settings& settings, float scaleFactor) const;
    Vec2 AimAnchor() const { return aimAnchor_; }
    Vec2 CurrentCursor() const { return currentCursor_; }
    Vec2 SmoothedVelocity() const { return smoothedVel_; }

    struct DragTransferState {
        InteractionState state = InteractionState::Idle;
        float radius = 14.0f;
        float angle = 0.0f;
        Vec2 vel{};
        uint32_t speckleSeed = 1;
        bool isFireplace = false;
        float heatRadius = 220.0f;
    };

    bool IsDraggingBall() const {
        return (state_ == InteractionState::DraggingBall || state_ == InteractionState::CollectingRoll) && activeBallId_ != 0;
    }

    bool IsDraggingFireplace() const {
        return state_ == InteractionState::DraggingFireplace && activeFireplaceId_ != 0;
    }

    // Extracts and removes the currently dragged snowball or fireplace for seamless cross-monitor drag hand-off.
    bool ExtractDraggedBall(PhysicsWorld& physics, DragTransferState& outState);

    // Adopts a ball transferred from another monitor while keeping the drag active.
    void AdoptDraggedBall(uint64_t ballId, InteractionState state, Vec2 localCursor, Vec2 vel, PhysicsWorld& physics);
    void AdoptDraggedFireplace(uint64_t fpId, Vec2 localCursor, PhysicsWorld& physics);

private:
    InteractionState state_ = InteractionState::Idle;
    uint64_t hoveredBallId_ = 0;
    uint64_t activeBallId_ = 0;
    uint64_t hoveredFireplaceId_ = 0;
    uint64_t activeFireplaceId_ = 0;
    uint64_t hoveredCloseFireplaceId_ = 0;
    uint64_t collectSurfaceId_ = 0;
    bool hoveredSnow_ = false;

    Vec2 aimAnchor_{};
    Vec2 currentCursor_{};
    Vec2 prevCursor_{};
    Vec2 smoothedVel_{};
    float collectAccum_ = 0.0f;

    struct MotionSample {
        Vec2 pos{};
        float dtSincePrev = 0.0f;
    };
    static constexpr size_t kMaxHistory = 12;
    MotionSample history_[kMaxHistory]{};
    size_t historyCount_ = 0;

    void ClearHistory(Vec2 startPos);
    void PushHistory(Vec2 pos, float dt);
    Vec2 ComputeReleaseVelocity(float scaleFactor) const;
};

} // namespace desktopsnow
