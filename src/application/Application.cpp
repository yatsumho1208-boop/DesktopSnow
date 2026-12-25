#include "desktopsnow/application/Application.hpp"
#include "desktopsnow/core/Logger.hpp"
#include "desktopsnow/settings/SettingsStorage.hpp"
#include "desktopsnow/settings/StartupManager.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <psapi.h>
#include <shellapi.h>

namespace desktopsnow {

namespace {
constexpr const wchar_t* kHostClassName = L"DesktopSnow_CoordinatorHostClass";
constexpr UINT WM_SHOW_EXISTING_SETTINGS = WM_APP + 55;

double QueryTimeSec() {
    static LARGE_INTEGER freq = []() {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) / static_cast<double>(freq.QuadPart);
}

uint64_t FileTimeToU64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | static_cast<uint64_t>(ft.dwLowDateTime);
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    Application* app = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<Application*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    } else {
        app = reinterpret_cast<Application*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (app) {
        return app->HandleHostMessage(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

Application::~Application() {
    Shutdown();
}

bool Application::Initialize(HINSTANCE hInstance, const LaunchOptions& opts) {
    hInstance_ = hInstance;
    options_ = opts;

    Logger::Instance().Initialize(opts.smokeTest);

    if (!opts.smokeTest) {
        singleInstanceMutex_ = CreateMutexW(nullptr, TRUE, L"Local\\DesktopSnow_SingleInstance_Mutex");
        if (singleInstanceMutex_ && GetLastError() == ERROR_ALREADY_EXISTS) {
            if (HWND existing = FindWindowW(kHostClassName, nullptr)) {
                PostMessageW(existing, WM_SHOW_EXISTING_SETTINGS, 0, 0);
            }
            LogInfo("Another instance of DesktopSnow is already running; signaled existing instance.");
            return false;
        }
    }

    if (!OverlayWindow::RegisterWindowClass(hInstance_) ||
        !SettingsWindow::RegisterWindowClass(hInstance_)) {
        LogError("Failed to register window classes.");
        return false;
    }

    if (!CreateHostWindow()) {
        LogError("Failed to create coordinator host window.");
        return false;
    }

    SettingsStorage::LoadSettings(settings_);
    settings_.general.startWithWindows = StartupManager::IsEnabled();
    settings_.ClampAll();

    if (!device_.Initialize()) {
        LogError("Failed to initialize Direct3D/Direct2D/DirectComposition device.");
        return false;
    }

    if (!opts.smokeTest) {
        trayIcon_.Create(hostHwnd_);
    }

    frameTimer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!frameTimer_) {
        frameTimer_ = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    }

    RebuildMonitors();
    windowTracker_.StartHooks();
    RefreshWindowAwareness(true);

    if (settings_.general.persistScene && !opts.smokeTest) {
        LoadPersistentScene();
    }

    if (opts.openSettingsOnStart && !opts.smokeTest) {
        OpenSettings();
    }

    running_ = true;
    LogInfo("DesktopSnow application initialized successfully.");
    return true;
}

bool Application::CreateHostWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = hInstance_;
    wc.lpszClassName = kHostClassName;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    // Hidden top-level WS_POPUP window (NOT HWND_MESSAGE) so WM_DISPLAYCHANGE and TaskbarCreated arrive.
    hostHwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kHostClassName,
        L"DesktopSnow Host",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInstance_, this);
    return hostHwnd_ != nullptr;
}

void Application::RebuildMonitors() {
    SavedSceneState preserved;
    for (const auto& sim : monitorSims_) {
        SavedMonitorScene ms;
        sim->ExportScene(ms);
        preserved.monitors.push_back(std::move(ms));
    }

    for (auto& sim : monitorSims_) {
        sim->Shutdown();
    }
    monitorSims_.clear();

    monitorManager_.Refresh();
    const auto& monitors = monitorManager_.GetMonitors();

    uint64_t seedBase = 0xD3570B500ULL;
    for (size_t i = 0; i < monitors.size(); ++i) {
        const auto& mon = monitors[i];
        if (settings_.display.monitorEnabled.find(mon.deviceName) == settings_.display.monitorEnabled.end()) {
            settings_.display.monitorEnabled[mon.deviceName] = true;
        }

        auto sim = std::make_unique<MonitorSimulation>();
        if (sim->Initialize(hInstance_, mon, device_, settings_, seedBase + i * 7919ULL)) {
            for (const auto& prev : preserved.monitors) {
                if (prev.deviceName == mon.deviceName) {
                    sim->ImportScene(prev);
                    break;
                }
            }
            monitorSims_.push_back(std::move(sim));
        }
    }

    if (settingsWindow_.IsOpen()) {
        settingsWindow_.SyncFromSettings(settings_, monitors);
    }
}

void Application::RefreshWindowAwareness(bool force) {
    double now = QueryTimeSec();
    double elapsed = now - lastWindowRefresh_;
    if (!force) {
        bool dirty = windowTracker_.ConsumeDirty();
        if (!dirty && elapsed < 0.50) {
            return;
        }
        // Throttle bursts of WinEvents (e.g., dragging windows) to ~25 Hz max
        if (dirty && elapsed < 0.04) {
            windowTracker_.MarkDirty();
            return;
        }
    } else {
        windowTracker_.ConsumeDirty();
    }
    lastWindowRefresh_ = now;

    const auto& monitors = monitorManager_.GetMonitors();
    windowTracker_.Refresh(monitors, GetCurrentProcessId(), settings_.performance.pauseOnFullscreen);

    const auto& windows = windowTracker_.GetOrderedWindows();
    const auto& taskbars = windowTracker_.GetTaskbars();

    for (auto& sim : monitorSims_) {
        const auto& devName = sim->Monitor().deviceName;
        bool enabled = settings_.IsMonitorEnabled(devName) && !settings_.general.paused;
        bool suppressed = windowTracker_.IsMonitorSuppressed(devName);
        sim->SetSuppressedAndEnabled(enabled, suppressed);
        if (sim->IsActive()) {
            sim->UpdateSurfaces(windows, taskbars, settings_);
        }
    }
}

void Application::RouteCrossMonitorTransfers(
    const std::vector<CrossMonitorParticle>& particles,
    const std::vector<CrossMonitorBall>& balls) {

    for (const auto& p : particles) {
        int idx = monitorManager_.FindMonitorIndexAtPoint(p.globalX, p.globalY);
        if (idx >= 0 && static_cast<size_t>(idx) < monitorSims_.size() && monitorSims_[static_cast<size_t>(idx)]->IsActive()) {
            monitorSims_[static_cast<size_t>(idx)]->InjectParticle(p);
        }
    }
    for (const auto& b : balls) {
        int idx = monitorManager_.FindMonitorIndexAtPoint(b.globalX, b.globalY);
        if (idx >= 0 && static_cast<size_t>(idx) < monitorSims_.size() && monitorSims_[static_cast<size_t>(idx)]->IsActive()) {
            monitorSims_[static_cast<size_t>(idx)]->InjectBall(b);
        }
    }
}

void Application::HandleDeviceLost() {
    LogWarn("Direct3D/DXGI device lost detected; recreating graphics resources.");
    for (auto& sim : monitorSims_) {
        sim->Shutdown();
    }
    if (device_.Initialize()) {
        RebuildMonitors();
        RefreshWindowAwareness(true);
    }
}

float Application::QueryWorkingSetMb() const {
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<float>(pmc.WorkingSetSize) / (1024.0f * 1024.0f);
    }
    return 0.0f;
}

int Application::Run() {
    const double startTime = QueryTimeSec();
    double prevTime = startTime;
    double physicsAccum = 0.0;
    double fpsWindowStart = startTime;
    uint64_t fpsWindowFrames = 0;

    FILETIME ftCreate{}, ftExit{}, ftKernelStart{}, ftUserStart{};
    GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernelStart, &ftUserStart);

    std::vector<CrossMonitorParticle> xferParticles;
    std::vector<CrossMonitorBall> xferBalls;
    xferParticles.reserve(64);
    xferBalls.reserve(8);

    MSG msg{};
    while (running_) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running_ = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running_) break;

        double now = QueryTimeSec();

        if (options_.smokeTest && (now - startTime) >= options_.smokeTestSeconds) {
            break;
        }

        if (displayChangePending_ && now >= displayChangeAt_) {
            displayChangePending_ = false;
            LogInfo("Handling WM_DISPLAYCHANGE: re-enumerating monitors.");
            RebuildMonitors();
            RefreshWindowAwareness(true);
        }

        RefreshWindowAwareness(false);

        int activeCount = 0;
        int suppressedCount = 0;
        for (const auto& sim : monitorSims_) {
            if (sim->IsActive()) ++activeCount;
            if (sim->IsSuppressed()) ++suppressedCount;
        }

        if (settings_.general.paused || activeCount == 0) {
            prevTime = now;
            physicsAccum = 0.0;
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 200, QS_ALLINPUT);
            continue;
        }

        int targetFps = settings_.performance.fpsLimit;
        if (settings_.performance.lowResourceMode) {
            targetFps = std::min(targetFps, 30);
        }
        if (settings_.performance.adaptiveIdleFps && !options_.smokeTest) {
            LASTINPUTINFO lii{sizeof(lii), 0};
            if (GetLastInputInfo(&lii)) {
                DWORD idleMs = GetTickCount() - lii.dwTime;
                if (idleMs > static_cast<DWORD>(settings_.performance.idleTimeoutSec) * 1000u) {
                    targetFps = std::min(targetFps, settings_.performance.lowResourceMode ? 20 : 30);
                }
            }
        }
        targetFps = Clamp(targetFps, 15, 144);
        const double targetFrameSec = 1.0 / static_cast<double>(targetFps);

        POINT cursorPt{};
        GetCursorPos(&cursorPt);
        Vec2 globalCursor{static_cast<float>(cursorPt.x), static_cast<float>(cursorPt.y)};
        bool anyMouseDown = ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) ||
                            ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);

        // Allow Esc to exit Shovel Mode from anywhere
        if (settings_.accumulation.shovelMode && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            Settings next = settings_;
            next.accumulation.shovelMode = false;
            ApplySettings(next, false);
        }

        // Seamless live cross-monitor mouse-drag hand-off for snowballs & fireplaces
        if (anyMouseDown) {
            int cursorMonIdx = monitorManager_.FindMonitorIndexAtPoint(globalCursor.x, globalCursor.y);
            if (cursorMonIdx >= 0 && static_cast<size_t>(cursorMonIdx) < monitorSims_.size() &&
                monitorSims_[static_cast<size_t>(cursorMonIdx)]->IsActive()) {
                for (size_t i = 0; i < monitorSims_.size(); ++i) {
                    if (static_cast<int>(i) == cursorMonIdx) continue;
                    if (monitorSims_[i]->IsDraggingBall()) {
                        InputController::DragTransferState state;
                        if (monitorSims_[i]->TryExtractDraggedBall(state)) {
                            monitorSims_[static_cast<size_t>(cursorMonIdx)]->AdoptDraggedBall(state, globalCursor);
                        }
                        break;
                    }
                }
            }
        }

        for (auto& sim : monitorSims_) {
            sim->UpdateHover(globalCursor, anyMouseDown);
        }

        double frameDt = Clamp(now - prevTime, 0.0, 0.1);
        prevTime = now;
        physicsAccum += frameDt;

        auto canTransferTo = [this](float gx, float gy) -> bool {
            int idx = monitorManager_.FindMonitorIndexAtPoint(gx, gy);
            return (idx >= 0 && static_cast<size_t>(idx) < monitorSims_.size() &&
                    monitorSims_[static_cast<size_t>(idx)]->IsActive());
        };

        constexpr double kFixedStep = static_cast<double>(PhysicsWorld::kFixedDt);
        int maxSubSteps = 4;
        while (physicsAccum >= kFixedStep && maxSubSteps-- > 0) {
            xferParticles.clear();
            xferBalls.clear();
            float simTime = static_cast<float>(now - startTime);

            // Update shared random shifting wind direction across all monitors
            float effectiveWind = settings_.display.windStrength;
            if (settings_.display.randomWind) {
                if (now >= windNextShiftAt_) {
                    windDirTarget_ = windRng_.Range(-1.0f, 1.0f);
                    windNextShiftAt_ = now + static_cast<double>(windRng_.Range(5.0f, 14.0f));
                }
                windDirCurrent_ += (windDirTarget_ - windDirCurrent_) * std::min(1.0f, PhysicsWorld::kFixedDt * 0.35f);
                float mag = std::max(0.25f, std::abs(settings_.display.windStrength));
                effectiveWind = windDirCurrent_ * mag;
            }

            for (size_t i = 0; i < monitorSims_.size(); ++i) {
                auto& sim = monitorSims_[i];
                if (!sim->IsActive()) continue;
                sim->FixedUpdate(PhysicsWorld::kFixedDt, simTime, settings_, effectiveWind, canTransferTo, xferParticles, xferBalls);
            }

            if (!xferParticles.empty() || !xferBalls.empty()) {
                RouteCrossMonitorTransfers(xferParticles, xferBalls);
            }

            physicsAccum -= kFixedStep;
        }

        float interpAlpha = static_cast<float>(Clamp(physicsAccum / kFixedStep, 0.0, 1.0));
        bool deviceLost = false;
        for (auto& sim : monitorSims_) {
            if (!sim->IsActive()) continue;
            HRESULT hr = sim->Render(settings_, interpAlpha);
            if (hr == D2DERR_RECREATE_TARGET || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
                deviceLost = true;
                break;
            }
        }
        if (deviceLost) {
            HandleDeviceLost();
            continue;
        }

        ++totalFramesRendered_;
        ++fpsWindowFrames;

        if (now - fpsWindowStart >= 0.5) {
            measuredFps_ = static_cast<float>(static_cast<double>(fpsWindowFrames) / (now - fpsWindowStart));
            fpsWindowStart = now;
            fpsWindowFrames = 0;
        }

        if (settingsWindow_.IsOpen() && (now - lastStatsUpdate_) >= 0.5) {
            lastStatsUpdate_ = now;
            RuntimeStats stats;
            stats.measuredFps = measuredFps_;
            stats.activeMonitors = activeCount;
            stats.suppressedMonitors = suppressedCount;
            stats.memoryMb = QueryWorkingSetMb();
            for (const auto& sim : monitorSims_) {
                stats.totalParticles += sim->ParticleCount();
                stats.totalSnowballs += sim->SnowballCount();
                stats.totalSnowmen += sim->SnowmanCount();
            }
            settingsWindow_.UpdateStats(stats);
        }

        const double nextFrameTime = now + targetFrameSec;
        while (running_) {
            double remaining = nextFrameTime - QueryTimeSec();
            if (remaining <= 0.0005) break;

            if (frameTimer_) {
                LARGE_INTEGER due{};
                due.QuadPart = -static_cast<LONGLONG>(remaining * 10000000.0);
                SetWaitableTimer(frameTimer_, &due, 0, nullptr, nullptr, FALSE);
                DWORD waitRes = MsgWaitForMultipleObjects(1, &frameTimer_, FALSE, 50, QS_ALLINPUT);
                if (waitRes == WAIT_OBJECT_0 + 1) {
                    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                        if (msg.message == WM_QUIT) {
                            running_ = false;
                            break;
                        }
                        TranslateMessage(&msg);
                        DispatchMessageW(&msg);
                    }
                    continue;
                }
            } else {
                Sleep(static_cast<DWORD>(remaining * 1000.0));
            }
            break;
        }
    }

    if (options_.smokeTest) {
        double totalElapsed = std::max(0.001, QueryTimeSec() - startTime);
        FILETIME ftKernelEnd{}, ftUserEnd{};
        GetProcessTimes(GetCurrentProcess(), &ftCreate, &ftExit, &ftKernelEnd, &ftUserEnd);
        double cpuSec = static_cast<double>(
            (FileTimeToU64(ftKernelEnd) - FileTimeToU64(ftKernelStart)) +
            (FileTimeToU64(ftUserEnd) - FileTimeToU64(ftUserStart))) / 10000000.0;
        SYSTEM_INFO si{};
        GetSystemInfo(&si);
        double cpuPctTotal = (cpuSec / totalElapsed) * 100.0 / std::max<DWORD>(1, si.dwNumberOfProcessors);
        double cpuPctSingleCore = (cpuSec / totalElapsed) * 100.0;
        double avgFps = static_cast<double>(totalFramesRendered_) / totalElapsed;
        float memMb = QueryWorkingSetMb();

        size_t totalParticles = 0;
        size_t totalSurfaces = 0;
        for (const auto& sim : monitorSims_) {
            totalParticles += sim->ParticleCount();
            totalSurfaces += sim->SurfaceCount();
        }

        char summary[512];
        std::snprintf(summary, sizeof(summary),
            "SMOKE_TEST_SUMMARY duration=%.2fs frames=%llu avg_fps=%.1f cpu_total=%.2f%% cpu_1core=%.2f%% ram=%.2fMB monitors=%zu active_particles=%zu tracked_windows=%zu surfaces=%zu",
            totalElapsed,
            static_cast<unsigned long long>(totalFramesRendered_),
            avgFps,
            cpuPctTotal,
            cpuPctSingleCore,
            memMb,
            monitorSims_.size(),
            totalParticles,
            windowTracker_.GetOrderedWindows().size(),
            totalSurfaces);
        LogInfo(summary);

        for (const auto& sim : monitorSims_) {
            char mbuf[256];
            std::snprintf(mbuf, sizeof(mbuf),
                "  MONITOR %s: %dx%d at (%d,%d) %s DPI=%u active=%d suppressed=%d surfaces=%zu particles=%zu",
                WideToUtf8(sim->Monitor().deviceName).c_str(),
                sim->Monitor().Width(), sim->Monitor().Height(),
                sim->Monitor().bounds.left, sim->Monitor().bounds.top,
                sim->Monitor().isPortrait ? "Portrait" : "Landscape",
                sim->Monitor().dpiX,
                sim->IsActive() ? 1 : 0,
                sim->IsSuppressed() ? 1 : 0,
                sim->SurfaceCount(),
                sim->ParticleCount());
            LogInfo(mbuf);
        }
    }

    return 0;
}

void Application::ApplySettings(const Settings& next, bool saveToDisk) {
    bool startupChanged = (next.general.startWithWindows != settings_.general.startWithWindows);
    settings_ = next;
    settings_.ClampAll();

    if (startupChanged) {
        StartupManager::SetEnabled(settings_.general.startWithWindows);
    }

    RefreshWindowAwareness(true);

    if (saveToDisk && !options_.smokeTest) {
        SettingsStorage::SaveSettings(settings_);
    }

    if (settingsWindow_.IsOpen()) {
        settingsWindow_.SyncFromSettings(settings_, monitorManager_.GetMonitors());
    }
}

void Application::OpenSettings() {
    SettingsCallbacks cb;
    cb.onSettingsChanged = [this](const Settings& s) {
        ApplySettings(s, true);
    };
    cb.onClearSnow = [this]() {
        for (auto& sim : monitorSims_) sim->ClearSnow();
    };
    cb.onClearBalls = [this]() {
        for (auto& sim : monitorSims_) sim->ClearBalls();
    };
    cb.onAddFireplace = [this]() {
        POINT pt{};
        GetCursorPos(&pt);
        Vec2 gc{static_cast<float>(pt.x), static_cast<float>(pt.y)};
        int idx = monitorManager_.FindMonitorIndexAtPoint(gc.x, gc.y);
        if (idx >= 0 && static_cast<size_t>(idx) < monitorSims_.size() && monitorSims_[static_cast<size_t>(idx)]->IsActive()) {
            monitorSims_[static_cast<size_t>(idx)]->AddFireplaceAtCursorOrCenter(gc, false, settings_);
            return;
        }
        for (auto& sim : monitorSims_) {
            if (sim->IsActive()) {
                sim->AddFireplaceAtCursorOrCenter(gc, false, settings_);
                return;
            }
        }
    };
    cb.onClearFireplaces = [this]() {
        for (auto& sim : monitorSims_) sim->ClearFireplaces();
    };
    cb.onTogglePause = [this]() {
        Settings next = settings_;
        next.general.paused = !next.general.paused;
        ApplySettings(next, true);
    };
    cb.onResetEnvironment = [this]() {
        for (auto& sim : monitorSims_) sim->ResetAll(settings_);
    };
    cb.onResetDefaults = [this]() {
        Settings def;
        def.general.startWithWindows = settings_.general.startWithWindows;
        for (const auto& m : monitorManager_.GetMonitors()) {
            def.display.monitorEnabled[m.deviceName] = true;
        }
        ApplySettings(def, true);
    };
    cb.onExitApp = [this]() {
        running_ = false;
        PostQuitMessage(0);
    };

    settingsWindow_.Show(hInstance_, settings_, monitorManager_.GetMonitors(), std::move(cb));
}

void Application::SavePersistentScene() {
    SavedSceneState state;
    for (const auto& sim : monitorSims_) {
        SavedMonitorScene ms;
        sim->ExportScene(ms);
        state.monitors.push_back(std::move(ms));
    }
    if (SettingsStorage::SaveSceneState(state)) {
        LogInfo("Saved persistent snow & snowmen scene state.");
    }
}

void Application::LoadPersistentScene() {
    SavedSceneState state;
    if (!SettingsStorage::LoadSceneState(state)) return;

    for (const auto& ms : state.monitors) {
        for (auto& sim : monitorSims_) {
            if (sim->Monitor().deviceName == ms.deviceName) {
                sim->ImportScene(ms);
                break;
            }
        }
    }
    LogInfo("Restored persistent snow & snowmen scene state.");
}

LRESULT Application::HandleHostMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (trayIcon_.GetTaskbarCreatedMessage() != 0 && msg == trayIcon_.GetTaskbarCreatedMessage()) {
        LogInfo("Windows Explorer taskbar recreated; restoring system tray icon.");
        trayIcon_.RestoreAfterExplorerRestart();
        windowTracker_.MarkDirty();
        return 0;
    }

    switch (msg) {
        case WM_SHOW_EXISTING_SETTINGS:
            OpenSettings();
            return 0;

        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
            displayChangePending_ = true;
            displayChangeAt_ = QueryTimeSec() + 0.25;
            return 0;

        case WM_SETTINGCHANGE:
            windowTracker_.MarkDirty();
            return 0;

        case WM_TRAYICON_CALLBACK: {
            UINT ev = LOWORD(lParam);
            if (ev == WM_LBUTTONDBLCLK || ev == NIN_SELECT || ev == NIN_KEYSELECT) {
                OpenSettings();
            } else if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU) {
                trayIcon_.ShowContextMenu(settings_.general.paused, settings_.general.startWithWindows, settings_.accumulation.shovelMode);
            }
            return 0;
        }

        case WM_COMMAND: {
            switch (LOWORD(wParam)) {
                case ID_TRAY_SETTINGS:
                    OpenSettings();
                    return 0;
                case ID_TRAY_PAUSE_RESUME: {
                    Settings next = settings_;
                    next.general.paused = !next.general.paused;
                    ApplySettings(next, true);
                    return 0;
                }
                case ID_TRAY_CLEAR_SNOW:
                    for (auto& sim : monitorSims_) sim->ClearSnow();
                    return 0;
                case ID_TRAY_CLEAR_BALLS:
                    for (auto& sim : monitorSims_) sim->ClearBalls();
                    return 0;
                case ID_TRAY_SHOVEL_MODE: {
                    Settings next = settings_;
                    next.accumulation.shovelMode = !next.accumulation.shovelMode;
                    ApplySettings(next, false);
                    return 0;
                }
                case ID_TRAY_ADD_FIREPLACE: {
                    POINT pt{};
                    GetCursorPos(&pt);
                    Vec2 gc{static_cast<float>(pt.x), static_cast<float>(pt.y)};
                    int idx = monitorManager_.FindMonitorIndexAtPoint(gc.x, gc.y);
                    if (idx >= 0 && static_cast<size_t>(idx) < monitorSims_.size() && monitorSims_[static_cast<size_t>(idx)]->IsActive()) {
                        monitorSims_[static_cast<size_t>(idx)]->AddFireplaceAtCursorOrCenter(gc, false, settings_);
                    } else {
                        for (auto& sim : monitorSims_) {
                            if (sim->IsActive()) {
                                sim->AddFireplaceAtCursorOrCenter(gc, false, settings_);
                                break;
                            }
                        }
                    }
                    return 0;
                }
                case ID_TRAY_CLEAR_FIREPLACES:
                    for (auto& sim : monitorSims_) sim->ClearFireplaces();
                    return 0;
                case ID_TRAY_SAVE_SCENE:
                    SavePersistentScene();
                    return 0;
                case ID_TRAY_RESET_ENV:
                    for (auto& sim : monitorSims_) sim->ResetAll(settings_);
                    return 0;
                case ID_TRAY_STARTUP: {
                    Settings next = settings_;
                    next.general.startWithWindows = !next.general.startWithWindows;
                    ApplySettings(next, true);
                    return 0;
                }
                case ID_TRAY_EXIT:
                    running_ = false;
                    PostQuitMessage(0);
                    return 0;
                default:
                    break;
            }
            break;
        }

        case WM_ENDSESSION:
            if (wParam) {
                Shutdown();
            }
            return 0;

        case WM_DESTROY:
            running_ = false;
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void Application::Shutdown() {
    if (!options_.smokeTest && !monitorSims_.empty()) {
        SettingsStorage::SaveSettings(settings_);
        if (settings_.general.persistScene) {
            SavePersistentScene();
        }
    }

    windowTracker_.StopHooks();
    settingsWindow_.Close();
    trayIcon_.Remove();

    for (auto& sim : monitorSims_) {
        sim->Shutdown();
    }
    monitorSims_.clear();

    device_.Shutdown();

    if (frameTimer_) {
        CloseHandle(frameTimer_);
        frameTimer_ = nullptr;
    }
    if (hostHwnd_) {
        DestroyWindow(hostHwnd_);
        hostHwnd_ = nullptr;
    }
    if (singleInstanceMutex_) {
        ReleaseMutex(singleInstanceMutex_);
        CloseHandle(singleInstanceMutex_);
        singleInstanceMutex_ = nullptr;
    }
}

} // namespace desktopsnow
