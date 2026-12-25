#pragma once

#include "desktopsnow/core/Math.hpp"

#include <cstdint>

namespace desktopsnow {

struct Fireplace {
    uint64_t id = 0;
    Vec2 pos{};             // Center position in monitor-local coordinates
    Vec2 vel{};
    float width = 64.0f;
    float height = 56.0f;
    float heatRadius = 220.0f;
    uint64_t restingSurfaceId = 0;
    bool grounded = false;
    bool grabbed = false;
    float animPhase = 0.0f;
    float emberAccum = 0.0f;

    Vec2 CloseButtonCenter(float scaleFactor) const {
        return {pos.x + width * 0.5f - 2.0f * scaleFactor, pos.y - height * 0.5f + 2.0f * scaleFactor};
    }

    float CloseButtonRadius(float scaleFactor) const {
        return 9.5f * scaleFactor;
    }
};

struct EmberParticle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float radius = 2.0f;
    float life = 0.0f;
    float maxLife = 0.8f;
    bool isSteam = false;
};

} // namespace desktopsnow
