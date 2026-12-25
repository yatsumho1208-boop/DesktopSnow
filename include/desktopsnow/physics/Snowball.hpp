#pragma once

#include "desktopsnow/core/Math.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

namespace desktopsnow {

struct Snowball {
    uint64_t id = 0;
    Vec2 pos{};
    Vec2 prevPos{};
    Vec2 vel{};
    float radius = 12.0f;
    float mass = 1.0f;
    float angle = 0.0f;
    float prevAngle = 0.0f;
    float angularVel = 0.0f;
    float restitution = 0.24f;
    float friction = 0.65f;
    float rollingResistance = 0.55f;
    bool grounded = false;
    bool grabbed = false;
    uint64_t restingSurfaceId = 0;
    uint64_t snowmanId = 0;
    uint32_t speckleSeed = 1;
    float rollAccumDist = 0.0f;

    static constexpr float kMinRadius = 8.0f;
    static constexpr float kSizeRingRefRadius = 85.0f; // Visual reference for rolling progress ring (actual radius is unlimited)
    static constexpr float kSnowDensity = 0.01f;

    const wchar_t* SizeTierLabel(float scaleFactor) const {
        float diam = (2.0f * radius) / std::max(0.5f, scaleFactor);
        if (diam < 28.0f) return L"Tiny";
        if (diam < 48.0f) return L"Small (Head)";
        if (diam < 76.0f) return L"Medium (Body)";
        if (diam < 112.0f) return L"Large (Base)";
        if (diam < 180.0f) return L"Giant";
        if (diam < 300.0f) return L"Mega";
        return L"Colossal";
    }

    void UpdateMass() {
        mass = kPi * radius * radius * kSnowDensity;
        if (mass < 0.5f) mass = 0.5f;
    }

    void AddVolume(float areaDelta, float) {
        if (areaDelta <= 0.0f) return;
        float currentArea = kPi * radius * radius;
        float nextArea = currentArea + areaDelta;
        radius = std::sqrt(std::max(1.0f, nextArea / kPi));
        UpdateMass();
    }

    void RemoveVolume(float areaDelta) {
        if (areaDelta <= 0.0f) return;
        float currentArea = kPi * radius * radius;
        float nextArea = std::max(0.0f, currentArea - areaDelta);
        radius = std::sqrt(nextArea / kPi);
        UpdateMass();
    }

    Vec2 InterpolatedPos(float alpha) const {
        return Lerp(prevPos, pos, alpha);
    }

    float InterpolatedAngle(float alpha) const {
        return Lerp(prevAngle, angle, alpha);
    }
};

struct Snowman {
    uint64_t id = 0;
    std::vector<uint64_t> ballIds; // [bottom, middle, (optional head)]
    float stableTimer = 0.0f;
    bool decorated = false;
    float hatTilt = 0.0f;
    int scarfColorIndex = 0;
};

} // namespace desktopsnow
