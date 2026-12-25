#pragma once

#include "desktopsnow/core/Math.hpp"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace desktopsnow {

enum class MonitorMode : uint8_t {
    All = 0,
    Selected = 1
};

struct DisplaySettings {
    bool enabled = true;
    MonitorMode monitorMode = MonitorMode::All;
    std::unordered_map<std::wstring, bool> monitorEnabled;
    float snowfallDensity = 1.0f;  // 0.1 - 3.0
    float snowflakeSize = 1.0f;    // 0.5 - 2.5
    float fallingSpeed = 1.0f;     // 0.3 - 2.5
    float windStrength = 0.35f;    // -2.0 - 2.0
    bool randomWind = true;        // Randomly shift wind direction & speed over time
};

struct AccumulationSettings {
    bool enabled = true;
    bool unlimitedDepth = false;
    float accumulationSpeed = 1.0f;   // 0.1 - 3.0
    float maxSnowDepth = 38.0f;       // 10 - 400 px (taskbar/floor)
    float windowMaxSnowDepth = 22.0f; // 6 - 160 px (window tops)
    bool shovelMode = false;          // Runtime tool toggle (not forced on restart)
    float shovelWidth = 44.0f;        // 24 - 90 px
    float fireplaceHeatRadius = 220.0f; // 100 - 500 px
    float fireplaceMeltSpeed = 1.0f;    // 0.3 - 3.0
};

struct PhysicsSettings {
    float collectionSensitivity = 1.0f; // 0.3 - 3.0
    float throwingStrength = 1.0f;      // 0.3 - 2.5
    float gravity = 780.0f;             // 200 - 1600 px/s^2
    float restitution = 0.24f;          // 0.0 - 0.8
    float breakThreshold = 760.0f;      // 350 - 1800 px/s
    bool snowmanDecorations = true;
};

struct PerformanceSettings {
    int fpsLimit = 60;              // 15 - 144
    int particleLimit = 350;        // 50 - 1500 per monitor
    bool lowResourceMode = false;
    bool adaptiveIdleFps = true;
    int idleTimeoutSec = 30;
    bool pauseOnFullscreen = true;
};

struct GeneralSettings {
    bool startWithWindows = false;
    bool paused = false;
    bool persistScene = true;
};

struct Settings {
    DisplaySettings display;
    AccumulationSettings accumulation;
    PhysicsSettings physics;
    PerformanceSettings performance;
    GeneralSettings general;

    bool IsMonitorEnabled(const std::wstring& deviceName) const {
        if (!display.enabled) return false;
        if (display.monitorMode == MonitorMode::All) {
            auto it = display.monitorEnabled.find(deviceName);
            if (it != display.monitorEnabled.end() && !it->second) return false;
            return true;
        }
        auto it = display.monitorEnabled.find(deviceName);
        return (it != display.monitorEnabled.end()) ? it->second : false;
    }

    void ClampAll() {
        display.snowfallDensity = Clamp(display.snowfallDensity, 0.1f, 3.0f);
        display.snowflakeSize = Clamp(display.snowflakeSize, 0.5f, 2.5f);
        display.fallingSpeed = Clamp(display.fallingSpeed, 0.3f, 2.5f);
        display.windStrength = Clamp(display.windStrength, -2.0f, 2.0f);

        accumulation.accumulationSpeed = Clamp(accumulation.accumulationSpeed, 0.1f, 3.0f);
        accumulation.maxSnowDepth = Clamp(accumulation.maxSnowDepth, 10.0f, 400.0f);
        accumulation.windowMaxSnowDepth = Clamp(accumulation.windowMaxSnowDepth, 6.0f, 160.0f);
        accumulation.shovelWidth = Clamp(accumulation.shovelWidth, 24.0f, 90.0f);
        accumulation.fireplaceHeatRadius = Clamp(accumulation.fireplaceHeatRadius, 100.0f, 500.0f);
        accumulation.fireplaceMeltSpeed = Clamp(accumulation.fireplaceMeltSpeed, 0.3f, 3.0f);

        physics.collectionSensitivity = Clamp(physics.collectionSensitivity, 0.3f, 3.0f);
        physics.throwingStrength = Clamp(physics.throwingStrength, 0.3f, 2.5f);
        physics.gravity = Clamp(physics.gravity, 200.0f, 1600.0f);
        physics.restitution = Clamp(physics.restitution, 0.0f, 0.8f);
        physics.breakThreshold = Clamp(physics.breakThreshold, 350.0f, 1800.0f);

        performance.fpsLimit = Clamp(performance.fpsLimit, 15, 144);
        performance.particleLimit = Clamp(performance.particleLimit, 50, 1500);
        performance.idleTimeoutSec = Clamp(performance.idleTimeoutSec, 5, 300);
    }
};

struct SavedSnowball {
    uint64_t id = 0;
    float localX = 0.0f;
    float localY = 0.0f;
    float radius = 14.0f;
    float angle = 0.0f;
    uint32_t speckleSeed = 0;
};

struct SavedSnowman {
    std::vector<uint64_t> ballIds;
    bool decorated = true;
    float hatTilt = 0.0f;
    int scarfColorIndex = 0;
};

struct SavedFireplace {
    uint64_t id = 0;
    float localX = 0.0f;
    float localY = 0.0f;
    float heatRadius = 220.0f;
};

struct SavedMonitorScene {
    std::wstring deviceName;
    float taskbarCellSize = 4.0f;
    std::vector<float> taskbarHeights;
    std::vector<SavedSnowball> snowballs;
    std::vector<SavedSnowman> snowmen;
    std::vector<SavedFireplace> fireplaces;
};

struct SavedSceneState {
    std::vector<SavedMonitorScene> monitors;
};

} // namespace desktopsnow
