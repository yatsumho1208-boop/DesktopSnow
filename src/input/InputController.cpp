#include "desktopsnow/input/InputController.hpp"
#include "desktopsnow/physics/PhysicsWorld.hpp"
#include "desktopsnow/snow/SnowAccumulation.hpp"

#include <algorithm>
#include <cmath>

namespace desktopsnow {

bool InputController::UpdateHover(
    Vec2 localCursor,
    bool cursorOnMonitor,
    bool anyMouseButtonDown,
    float scaleFactor,
    const PhysicsWorld& physics,
    const SnowAccumulation& accumulation,
    bool shovelMode) {

    currentCursor_ = localCursor;

    // While actively capturing a drag, stay interactive
    if (state_ != InteractionState::Idle) {
        return true;
    }

    // Safety: never intercept mouse clicks/drags that started in another application
    if (!cursorOnMonitor || anyMouseButtonDown) {
        hoveredBallId_ = 0;
        hoveredFireplaceId_ = 0;
        hoveredCloseFireplaceId_ = 0;
        hoveredSnow_ = false;
        return false;
    }

    // Check fireplace close badge / fireplace body first (interactive in both Normal and Shovel mode)
    if (const auto* fpClose = physics.HitTestFireplaceCloseButton(localCursor.x, localCursor.y, scaleFactor)) {
        hoveredCloseFireplaceId_ = fpClose->id;
        hoveredFireplaceId_ = fpClose->id;
        hoveredBallId_ = 0;
        hoveredSnow_ = false;
        return true;
    }
    hoveredCloseFireplaceId_ = 0;

    if (const auto* fp = physics.HitTestFireplace(localCursor.x, localCursor.y, scaleFactor)) {
        hoveredFireplaceId_ = fp->id;
        hoveredBallId_ = 0;
        hoveredSnow_ = false;
        return true;
    }
    hoveredFireplaceId_ = 0;

    if (const auto* ball = physics.HitTestSnowball(localCursor.x, localCursor.y, scaleFactor)) {
        hoveredBallId_ = ball->id;
        hoveredSnow_ = false;
        return true;
    }

    hoveredBallId_ = 0;
    SnowHit sh = accumulation.HitTest(localCursor.x, localCursor.y);
    hoveredSnow_ = sh.hit;
    (void)shovelMode;
    return hoveredSnow_;
}

void InputController::ClearHistory(Vec2 startPos) {
    historyCount_ = 1;
    history_[0] = {startPos, 0.0f};
}

void InputController::PushHistory(Vec2 pos, float dt) {
    if (historyCount_ < kMaxHistory) {
        history_[historyCount_++] = {pos, dt};
    } else {
        for (size_t i = 1; i < kMaxHistory; ++i) {
            history_[i - 1] = history_[i];
        }
        history_[kMaxHistory - 1] = {pos, dt};
    }
}

Vec2 InputController::ComputeReleaseVelocity(float scaleFactor) const {
    if (historyCount_ < 2) return smoothedVel_;

    // Walk backwards up to ~70ms to compute a crisp flick velocity unaffected by a tiny release pause
    float totalDt = 0.0f;
    size_t oldest = historyCount_ - 1;
    while (oldest > 0 && totalDt < 0.07f) {
        totalDt += std::max(0.004f, history_[oldest].dtSincePrev);
        --oldest;
    }
    if (totalDt < 0.008f) return smoothedVel_;

    Vec2 histVel = (history_[historyCount_ - 1].pos - history_[oldest].pos) / totalDt;
    float maxSpd = 1600.0f * scaleFactor;
    float len = histVel.Length();
    if (len > maxSpd) {
        histVel *= (maxSpd / len);
    }
    return histVel;
}

void InputController::OnLeftDown(
    Vec2 localCursor,
    bool shiftHeld,
    float scaleFactor,
    PhysicsWorld& physics,
    SnowAccumulation& accumulation,
    const Settings& settings) {

    currentCursor_ = localCursor;
    prevCursor_ = localCursor;
    smoothedVel_ = {};
    ClearHistory(localCursor);

    // Fireplace close badge removes that individual fireplace
    if (auto* fpClose = physics.HitTestFireplaceCloseButton(localCursor.x, localCursor.y, scaleFactor)) {
        physics.RemoveFireplace(fpClose->id);
        hoveredCloseFireplaceId_ = 0;
        hoveredFireplaceId_ = 0;
        return;
    }

    // Dragging an existing fireplace works in both Normal and Shovel modes
    if (auto* fp = physics.HitTestFireplace(localCursor.x, localCursor.y, scaleFactor)) {
        activeFireplaceId_ = fp->id;
        state_ = InteractionState::DraggingFireplace;
        fp->grabbed = true;
        fp->vel = {};
        fp->restingSurfaceId = 0;
        return;
    }

    // SHOVEL MODE: Left-click & drag completely removes snow and snowballs!
    if (settings.accumulation.shovelMode) {
        state_ = InteractionState::Shoveling;
        float halfW = settings.accumulation.shovelWidth * 0.5f * scaleFactor;
        float cleared = accumulation.ShovelClearSnow(localCursor.x, localCursor.y, halfW);
        if (cleared > 0.1f) {
            physics.SpawnBurst(localCursor, 160.0f * scaleFactor, 6, 2.8f * scaleFactor);
        }
        if (auto* ball = physics.HitTestSnowball(localCursor.x, localCursor.y, scaleFactor)) {
            physics.SpawnBurst(ball->pos, 220.0f * scaleFactor, 16, 3.2f * scaleFactor);
            physics.RemoveSnowball(ball->id);
        }
        return;
    }

    // Check existing snowball first (exact same hitbox as UpdateHover)
    if (auto* ball = physics.HitTestSnowball(localCursor.x, localCursor.y, scaleFactor)) {
        activeBallId_ = ball->id;
        if (shiftHeld) {
            state_ = InteractionState::AimingThrow;
            aimAnchor_ = ball->pos;
            ball->grabbed = true;
            ball->vel = {};
            ball->angularVel = 0.0f;
        } else {
            state_ = InteractionState::DraggingBall;
            ball->grabbed = true;
            ball->vel = {};
            ball->angularVel = 0.0f;
            ball->restingSurfaceId = 0;
            ball->snowmanId = 0;
        }
        return;
    }

    // Otherwise check accumulated snow to start collecting & rolling a new snowball!
    SnowHit sh = accumulation.HitTest(localCursor.x, localCursor.y);
    if (sh.hit) {
        state_ = InteractionState::CollectingRoll;
        collectSurfaceId_ = sh.surfaceId;
        collectAccum_ = 0.0f;

        float carved = accumulation.CarveSnow(
            localCursor.x, localCursor.y, 12.0f * scaleFactor,
            settings.physics.collectionSensitivity * 0.7f, sh.surfaceId);
        float initRadius = Clamp(
            (8.5f + std::sqrt(std::max(0.0f, carved) * 0.16f)) * scaleFactor,
            Snowball::kMinRadius * scaleFactor, 13.0f * scaleFactor);

        Vec2 spawnPos = localCursor;
        float supportY = 0.0f;
        uint64_t supportId = 0;
        if (accumulation.QuerySupportSurfaceY(spawnPos.x, spawnPos.y + initRadius, initRadius, scaleFactor, supportY, supportId)) {
            if (spawnPos.y + initRadius > supportY) {
                spawnPos.y = supportY - initRadius;
            }
        }
        activeBallId_ = physics.SpawnSnowball(spawnPos, initRadius, Vec2{}, scaleFactor);
        if (auto* b = physics.FindSnowball(activeBallId_)) {
            b->grabbed = true;
            b->restingSurfaceId = sh.surfaceId;
        }
    }
}

void InputController::OnRightDown(Vec2 localCursor, float scaleFactor, PhysicsWorld& physics) {
    currentCursor_ = localCursor;
    prevCursor_ = localCursor;
    smoothedVel_ = {};
    ClearHistory(localCursor);

    // Right-click removes an individual fireplace cleanly
    if (auto* fp = physics.HitTestFireplace(localCursor.x, localCursor.y, scaleFactor)) {
        physics.RemoveFireplace(fp->id);
        hoveredFireplaceId_ = 0;
        hoveredCloseFireplaceId_ = 0;
        return;
    }

    if (auto* ball = physics.HitTestSnowball(localCursor.x, localCursor.y, scaleFactor)) {
        activeBallId_ = ball->id;
        state_ = InteractionState::AimingThrow;
        aimAnchor_ = ball->pos;
        ball->grabbed = true;
        ball->vel = {};
        ball->angularVel = 0.0f;
        ball->restingSurfaceId = 0;
        ball->snowmanId = 0;
    }
}

void InputController::OnMouseMove(
    Vec2 localCursor,
    float dt,
    float scaleFactor,
    PhysicsWorld& physics,
    SnowAccumulation& accumulation,
    const Settings& settings) {

    float safeDt = std::max(0.004f, dt);
    Vec2 instVel = (localCursor - prevCursor_) / safeDt;
    smoothedVel_ = Lerp(smoothedVel_, instVel, 0.35f);
    prevCursor_ = localCursor;
    currentCursor_ = localCursor;
    PushHistory(localCursor, safeDt);

    if (state_ == InteractionState::Idle) return;

    if (state_ == InteractionState::Shoveling) {
        float halfW = settings.accumulation.shovelWidth * 0.5f * scaleFactor;
        float cleared = accumulation.ShovelClearSnow(localCursor.x, localCursor.y, halfW);
        if (cleared > 0.1f) {
            physics.SpawnBurst(localCursor, 180.0f * scaleFactor, 5, 2.8f * scaleFactor);
        }
        if (auto* ball = physics.HitTestSnowball(localCursor.x, localCursor.y, scaleFactor)) {
            physics.SpawnBurst(ball->pos, 240.0f * scaleFactor, 16, 3.2f * scaleFactor);
            physics.RemoveSnowball(ball->id);
        }
        return;
    }

    if (state_ == InteractionState::DraggingFireplace) {
        Fireplace* fp = physics.FindFireplace(activeFireplaceId_);
        if (!fp) {
            state_ = InteractionState::Idle;
            activeFireplaceId_ = 0;
            return;
        }
        float tx = Lerp(fp->pos.x, localCursor.x, 0.72f);
        float ty = Lerp(fp->pos.y, localCursor.y, 0.72f);
        float supportY = 0.0f;
        uint64_t supportId = 0;
        if (accumulation.QuerySupportSurfaceY(tx, ty + fp->height * 0.5f, fp->width * 0.5f, scaleFactor, supportY, supportId)) {
            // Keep fireplace cleanly above the taskbar
            float floorY = supportY + std::min(10.0f * scaleFactor, 0.0f);
            if (ty + fp->height * 0.5f > floorY) {
                ty = floorY - fp->height * 0.5f;
            }
        }
        fp->pos = {tx, ty};
        return;
    }

    Snowball* ball = physics.FindSnowball(activeBallId_);
    if (!ball) {
        state_ = InteractionState::Idle;
        activeBallId_ = 0;
        return;
    }

    if (state_ == InteractionState::CollectingRoll) {
        Vec2 oldPos = ball->pos;
        ball->prevPos = oldPos;
        ball->prevAngle = ball->angle;

        // Smooth horizontal follow riding ON TOP of the snow contour (never sinking into the taskbar!)
        float targetX = Lerp(oldPos.x, localCursor.x, 0.55f);
        float targetY = Lerp(oldPos.y, localCursor.y, 0.55f);
        float supportY = 0.0f;
        uint64_t supportId = 0;
        if (accumulation.QuerySupportSurfaceY(targetX, targetY + ball->radius, ball->radius, scaleFactor, supportY, supportId)) {
            if (targetY + ball->radius > supportY) {
                targetY = supportY - ball->radius;
            }
        }

        float dx = targetX - oldPos.x;
        ball->pos = {targetX, targetY};
        ball->angle += dx / std::max(4.0f, ball->radius);
        ball->vel = smoothedVel_ * 0.45f;

        // Gradually shave only a thin top ribbon proportional to actual horizontal distance rolled
        float rollDistDx = std::abs(dx);
        if (rollDistDx >= 1.5f * scaleFactor) {
            float carved = accumulation.RollCarveSnow(
                ball->pos.x, ball->pos.y + ball->radius, ball->radius,
                rollDistDx, settings.physics.collectionSensitivity, collectSurfaceId_);
            if (carved > 0.01f) {
                ball->AddVolume(carved * 1.15f * settings.physics.collectionSensitivity, scaleFactor);
                // Re-clamp above snow surface after growing so ball always sits cleanly ON TOP
                if (accumulation.QuerySupportSurfaceY(ball->pos.x, ball->pos.y + ball->radius, ball->radius, scaleFactor, supportY, supportId)) {
                    if (ball->pos.y + ball->radius > supportY) {
                        ball->pos.y = supportY - ball->radius;
                    }
                }
            }
        }
    } else if (state_ == InteractionState::DraggingBall) {
        Vec2 oldPos = ball->pos;
        ball->prevPos = oldPos;
        ball->prevAngle = ball->angle;

        float targetX = Lerp(oldPos.x, localCursor.x, 0.62f);
        float targetY = Lerp(oldPos.y, localCursor.y, 0.62f);
        float supportY = 0.0f;
        uint64_t supportId = 0;
        bool onSnowSupport = false;
        if (accumulation.QuerySupportSurfaceY(targetX, targetY + ball->radius, ball->radius, scaleFactor, supportY, supportId)) {
            if (targetY + ball->radius >= supportY - 4.0f * scaleFactor) {
                onSnowSupport = true;
            }
            // Hard lower bound: never drag a snowball down through the snow or across the taskbar!
            if (targetY + ball->radius > supportY) {
                targetY = supportY - ball->radius;
            }
        }

        float dx = targetX - oldPos.x;
        float dy = targetY - oldPos.y;
        ball->pos = {targetX, targetY};
        ball->vel = smoothedVel_ * 0.65f;

        // Only roll & collect snow when resting on snow AND rolling predominantly horizontally!
        // Placing gently downward or moving slowly does ZERO carving so you can set balls on snow piles cleanly.
        float rollDistDx = std::abs(dx);
        if (onSnowSupport && rollDistDx >= 2.0f * scaleFactor && rollDistDx > std::abs(dy) * 1.4f) {
            float carved = accumulation.RollCarveSnow(
                ball->pos.x, ball->pos.y + ball->radius, ball->radius,
                rollDistDx, settings.physics.collectionSensitivity, supportId);
            if (carved > 0.01f) {
                ball->angle += dx / std::max(4.0f, ball->radius);
                ball->AddVolume(carved * 1.05f * settings.physics.collectionSensitivity, scaleFactor);
                if (accumulation.QuerySupportSurfaceY(ball->pos.x, ball->pos.y + ball->radius, ball->radius, scaleFactor, supportY, supportId)) {
                    if (ball->pos.y + ball->radius > supportY) {
                        ball->pos.y = supportY - ball->radius;
                    }
                }
            }
        }
    } else if (state_ == InteractionState::AimingThrow) {
        // Keep snowball at anchor while dragging backwards to aim
        ball->pos = aimAnchor_;
        ball->prevPos = aimAnchor_;
    }
}

Vec2 InputController::AimLaunchVelocity(const Settings& settings, float scaleFactor) const {
    if (state_ != InteractionState::AimingThrow) return {};
    Vec2 pull = aimAnchor_ - currentCursor_;
    float dist = pull.Length();
    if (dist < 4.0f) return {};
    float maxPull = 280.0f * scaleFactor;
    float clampedDist = std::min(dist, maxPull);
    float speedFactor = 4.6f * settings.physics.throwingStrength;
    // Slight bonus from quick pointer flick while releasing
    float flickBonus = Clamp(smoothedVel_.Length() * 0.08f, 0.0f, 180.0f * scaleFactor);
    return pull.Normalized() * (clampedDist * speedFactor + flickBonus);
}

void InputController::OnLeftUp(Vec2 localCursor, float scaleFactor, PhysicsWorld& physics, const SnowAccumulation& accumulation, const Settings& settings) {
    currentCursor_ = localCursor;
    if (state_ == InteractionState::Shoveling) {
        state_ = InteractionState::Idle;
        return;
    }
    if (state_ == InteractionState::DraggingFireplace) {
        if (auto* fp = physics.FindFireplace(activeFireplaceId_)) {
            fp->grabbed = false;
            fp->vel = {};
        }
        state_ = InteractionState::Idle;
        activeFireplaceId_ = 0;
        return;
    }
    if (state_ == InteractionState::AimingThrow) {
        if (auto* ball = physics.FindSnowball(activeBallId_)) {
            ball->grabbed = false;
            ball->vel = AimLaunchVelocity(settings, scaleFactor);
            ball->angularVel = ball->vel.x / std::max(6.0f, ball->radius);
        }
        state_ = InteractionState::Idle;
        activeBallId_ = 0;
        return;
    }

    if (state_ == InteractionState::CollectingRoll || state_ == InteractionState::DraggingBall) {
        if (auto* ball = physics.FindSnowball(activeBallId_)) {
            ball->grabbed = false;
            Vec2 relVel = ComputeReleaseVelocity(scaleFactor);
            float releaseSpeed = relVel.Length();
            if (releaseSpeed < 120.0f * scaleFactor) {
                // Gentle placement: settle softly ON TOP of snow surface (zero bounce, zero carving)
                float supportY = 0.0f;
                uint64_t supportId = 0;
                if (accumulation.QuerySupportSurfaceY(ball->pos.x, ball->pos.y + ball->radius, ball->radius, scaleFactor, supportY, supportId) &&
                    ball->pos.y + ball->radius >= supportY - 12.0f * scaleFactor) {
                    ball->pos.y = supportY - ball->radius;
                    ball->prevPos = ball->pos;
                    ball->vel = {};
                    ball->angularVel = 0.0f;
                    ball->grounded = true;
                    ball->restingSurfaceId = supportId;
                } else {
                    ball->vel = relVel * 0.12f;
                    ball->angularVel = ball->vel.x / std::max(6.0f, ball->radius);
                }
            } else {
                // Brisk flick throws the snowball cleanly!
                Vec2 launch = relVel * (0.95f * settings.physics.throwingStrength);
                float maxSpd = 1600.0f * scaleFactor;
                float len = launch.Length();
                if (len > maxSpd) launch *= (maxSpd / len);
                ball->vel = launch;
                ball->angularVel = ball->vel.x / std::max(6.0f, ball->radius);
            }
        }
        state_ = InteractionState::Idle;
        activeBallId_ = 0;
    }
}

void InputController::OnRightUp(Vec2 localCursor, float scaleFactor, PhysicsWorld& physics, const Settings& settings) {
    currentCursor_ = localCursor;
    if (state_ == InteractionState::AimingThrow) {
        if (auto* ball = physics.FindSnowball(activeBallId_)) {
            ball->grabbed = false;
            ball->vel = AimLaunchVelocity(settings, scaleFactor);
            ball->angularVel = ball->vel.x / std::max(6.0f, ball->radius);
        }
        state_ = InteractionState::Idle;
        activeBallId_ = 0;
    }
}

void InputController::Cancel(PhysicsWorld& physics) {
    if (activeBallId_ != 0) {
        if (auto* ball = physics.FindSnowball(activeBallId_)) {
            ball->grabbed = false;
            ball->vel = {};
        }
    }
    if (activeFireplaceId_ != 0) {
        if (auto* fp = physics.FindFireplace(activeFireplaceId_)) {
            fp->grabbed = false;
            fp->vel = {};
        }
    }
    state_ = InteractionState::Idle;
    activeBallId_ = 0;
    activeFireplaceId_ = 0;
}

bool InputController::ExtractDraggedBall(PhysicsWorld& physics, DragTransferState& outState) {
    if (IsDraggingFireplace()) {
        Fireplace* fp = physics.FindFireplace(activeFireplaceId_);
        if (!fp) {
            state_ = InteractionState::Idle;
            activeFireplaceId_ = 0;
            return false;
        }
        outState.isFireplace = true;
        outState.state = InteractionState::DraggingFireplace;
        outState.heatRadius = fp->heatRadius;
        uint64_t removeId = fp->id;
        state_ = InteractionState::Idle;
        activeFireplaceId_ = 0;
        hoveredFireplaceId_ = 0;
        hoveredCloseFireplaceId_ = 0;
        physics.RemoveFireplace(removeId);
        return true;
    }

    if (!IsDraggingBall()) return false;
    Snowball* ball = physics.FindSnowball(activeBallId_);
    if (!ball) {
        state_ = InteractionState::Idle;
        activeBallId_ = 0;
        return false;
    }

    outState.isFireplace = false;
    outState.state = InteractionState::DraggingBall; // Keep dragging smoothly on target monitor
    outState.radius = ball->radius;
    outState.angle = ball->angle;
    outState.vel = smoothedVel_;
    outState.speckleSeed = ball->speckleSeed;

    uint64_t removeId = ball->id;
    state_ = InteractionState::Idle;
    activeBallId_ = 0;
    hoveredBallId_ = 0;
    hoveredSnow_ = false;
    physics.RemoveSnowball(removeId);
    return true;
}

void InputController::AdoptDraggedFireplace(uint64_t fpId, Vec2 localCursor, PhysicsWorld& physics) {
    state_ = InteractionState::DraggingFireplace;
    activeFireplaceId_ = fpId;
    hoveredFireplaceId_ = fpId;
    hoveredBallId_ = 0;
    hoveredSnow_ = false;
    currentCursor_ = localCursor;
    prevCursor_ = localCursor;
    if (auto* fp = physics.FindFireplace(fpId)) {
        fp->grabbed = true;
        fp->restingSurfaceId = 0;
    }
}

void InputController::AdoptDraggedBall(uint64_t ballId, InteractionState state, Vec2 localCursor, Vec2 vel, PhysicsWorld& physics) {
    state_ = state;
    activeBallId_ = ballId;
    hoveredBallId_ = ballId;
    hoveredSnow_ = false;
    currentCursor_ = localCursor;
    prevCursor_ = localCursor;
    smoothedVel_ = vel;
    if (auto* ball = physics.FindSnowball(ballId)) {
        ball->grabbed = true;
        ball->restingSurfaceId = 0;
        ball->snowmanId = 0;
    }
}

} // namespace desktopsnow
