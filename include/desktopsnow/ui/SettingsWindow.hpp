#pragma once

#include "desktopsnow/core/Types.hpp"
#include "desktopsnow/settings/Settings.hpp"

#include <functional>
#include <vector>
#include <windows.h>

namespace desktopsnow {

struct RuntimeStats {
    float measuredFps = 0.0f;
    size_t totalParticles = 0;
    size_t totalSnowballs = 0;
    size_t totalSnowmen = 0;
    float memoryMb = 0.0f;
    int activeMonitors = 0;
    int suppressedMonitors = 0;
};

struct SettingsCallbacks {
    std::function<void(const Settings&)> onSettingsChanged;
    std::function<void()> onClearSnow;
    std::function<void()> onClearBalls;
    std::function<void()> onAddFireplace;
    std::function<void()> onClearFireplaces;
    std::function<void()> onTogglePause;
    std::function<void()> onResetEnvironment;
    std::function<void()> onResetDefaults;
    std::function<void()> onExitApp;
};

class SettingsWindow {
public:
    SettingsWindow() = default;
    ~SettingsWindow();

    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    static bool RegisterWindowClass(HINSTANCE hInstance);

    void Show(HINSTANCE hInstance, const Settings& settings, const std::vector<MonitorInfo>& monitors, SettingsCallbacks cb);
    void Close();
    bool IsOpen() const { return hwnd_ != nullptr && IsWindow(hwnd_); }
    HWND Hwnd() const { return hwnd_; }

    void SyncFromSettings(const Settings& settings, const std::vector<MonitorInfo>& monitors);
    void UpdateStats(const RuntimeStats& stats);

    LRESULT HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    struct ControlInfo {
        HWND hwnd = nullptr;
        int tab = 0;
    };

    struct SliderBinding {
        HWND slider = nullptr;
        HWND valueLabel = nullptr;
        int controlId = 0;
        float minVal = 0.0f;
        float maxVal = 1.0f;
        int steps = 100;
        const wchar_t* fmt = L"%.2f";
    };

    void BuildControls();
    void RebuildMonitorCheckboxes();
    void SwitchTab(int tabIndex);
    void ApplyControlsToSettings();
    void PushSettingsToControls();
    void UpdateSliderLabel(const SliderBinding& sb);
    HWND AddControl(HWND h, int tab);

    HWND hwnd_ = nullptr;
    HWND tabCtrl_ = nullptr;
    HFONT uiFont_ = nullptr;
    HFONT boldFont_ = nullptr;
    int currentTab_ = 0;
    bool updatingControls_ = false;

    Settings settings_{};
    std::vector<MonitorInfo> monitors_;
    SettingsCallbacks callbacks_;

    std::vector<ControlInfo> controls_;
    std::vector<SliderBinding> sliders_;
    std::vector<HWND> monitorCheckboxes_;

    HWND chkDisplayEnabled_ = nullptr;
    HWND chkRandomWind_ = nullptr;
    HWND radAllMonitors_ = nullptr;
    HWND radSelMonitors_ = nullptr;
    HWND chkAccumEnabled_ = nullptr;
    HWND chkUnlimitedDepth_ = nullptr;
    HWND chkShovelMode_ = nullptr;
    HWND chkDecorations_ = nullptr;
    HWND chkLowResource_ = nullptr;
    HWND chkAdaptiveIdle_ = nullptr;
    HWND chkPauseFullscreen_ = nullptr;
    HWND lblLiveStats_ = nullptr;
    HWND chkStartup_ = nullptr;
    HWND chkPersistScene_ = nullptr;
    HWND btnPauseResume_ = nullptr;
};

} // namespace desktopsnow
