#pragma once

#include "desktopsnow/application/MonitorSimulation.hpp"
#include "desktopsnow/rendering/D3DDeviceContext.hpp"
#include "desktopsnow/settings/Settings.hpp"
#include "desktopsnow/ui/SettingsWindow.hpp"
#include "desktopsnow/windows/MonitorManager.hpp"
#include "desktopsnow/windows/TrayIcon.hpp"
#include "desktopsnow/windows/WindowTracker.hpp"

#include <memory>
#include <vector>
#include <windows.h>

namespace desktopsnow {

struct LaunchOptions {
    bool smokeTest = false;
    double smokeTestSeconds = 6.0;
    bool openSettingsOnStart = false;
};

class Application {
public:
    Application() = default;
    ~Application();

    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;

    bool Initialize(HINSTANCE hInstance, const LaunchOptions& opts);
    int Run();
    void Shutdown();

    LRESULT HandleHostMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    bool CreateHostWindow();
    void RebuildMonitors();
    void RefreshWindowAwareness(bool force);
    void ApplySettings(const Settings& next, bool saveToDisk);
    void OpenSettings();
    void SavePersistentScene();
    void LoadPersistentScene();
    void HandleDeviceLost();
    void RouteCrossMonitorTransfers(
        const std::vector<CrossMonitorParticle>& particles,
        const std::vector<CrossMonitorBall>& balls);
    float QueryWorkingSetMb() const;

    HINSTANCE hInstance_ = nullptr;
    LaunchOptions options_{};
    HWND hostHwnd_ = nullptr;
    HANDLE singleInstanceMutex_ = nullptr;
    HANDLE frameTimer_ = nullptr;

    Settings settings_{};
    D3DDeviceContext device_{};
    MonitorManager monitorManager_{};
    WindowTracker windowTracker_{};
    TrayIcon trayIcon_{};
    SettingsWindow settingsWindow_{};
    std::vector<std::unique_ptr<MonitorSimulation>> monitorSims_;

    bool running_ = false;
    bool displayChangePending_ = false;
    double displayChangeAt_ = 0.0;
    double lastWindowRefresh_ = 0.0;
    double lastStatsUpdate_ = 0.0;

    uint64_t totalFramesRendered_ = 0;
    float measuredFps_ = 0.0f;

    // Shared random shifting wind across all monitors
    Rng windRng_{0xB101D541ULL};
    float windDirCurrent_ = 0.35f;
    float windDirTarget_ = 0.35f;
    double windNextShiftAt_ = 0.0;
};

} // namespace desktopsnow
