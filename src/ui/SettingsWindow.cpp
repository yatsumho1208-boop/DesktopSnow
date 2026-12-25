#include "desktopsnow/ui/SettingsWindow.hpp"
#include "desktopsnow/core/Logger.hpp"

#include <algorithm>
#include <cmath>
#include <commctrl.h>
#include <cstdio>

namespace desktopsnow {

namespace {
constexpr const wchar_t* kSettingsClassName = L"DesktopSnow_SettingsWindowClass";

enum ControlId : int {
    IDC_TAB = 2000,
    IDC_CHK_DISPLAY_ENABLED,
    IDC_RAD_ALL_MONITORS,
    IDC_RAD_SEL_MONITORS,
    IDC_SLD_DENSITY,
    IDC_SLD_SIZE,
    IDC_SLD_SPEED,
    IDC_SLD_WIND,
    IDC_CHK_RANDOM_WIND,

    IDC_CHK_ACCUM_ENABLED,
    IDC_CHK_UNLIMITED_DEPTH,
    IDC_SLD_ACCUM_SPEED,
    IDC_SLD_MAX_DEPTH,
    IDC_SLD_WIN_DEPTH,
    IDC_BTN_CLEAR_SNOW,
    IDC_CHK_SHOVEL_MODE,
    IDC_SLD_SHOVEL_WIDTH,
    IDC_SLD_FP_RADIUS,
    IDC_SLD_FP_MELT,
    IDC_BTN_ADD_FIREPLACE,
    IDC_BTN_CLEAR_FIREPLACES,

    IDC_SLD_COLLECT_SENS,
    IDC_SLD_THROW_STR,
    IDC_SLD_GRAVITY,
    IDC_SLD_RESTITUTION,
    IDC_SLD_BREAK_THRESH,
    IDC_CHK_DECORATIONS,
    IDC_BTN_CLEAR_BALLS,

    IDC_SLD_FPS_LIMIT,
    IDC_SLD_PARTICLE_LIMIT,
    IDC_CHK_LOW_RESOURCE,
    IDC_CHK_ADAPTIVE_IDLE,
    IDC_CHK_PAUSE_FULLSCREEN,
    IDC_LBL_STATS,

    IDC_CHK_STARTUP,
    IDC_CHK_PERSIST,
    IDC_BTN_PAUSE_RESUME,
    IDC_BTN_RESET_ENV,
    IDC_BTN_RESET_DEFAULTS,
    IDC_BTN_EXIT_APP,

    IDC_MON_CHECK_BASE = 2200
};

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    SettingsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<SettingsWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->HandleMessage(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int FloatToPos(float v, float lo, float hi, int steps) {
    float t = Clamp((v - lo) / std::max(1e-5f, hi - lo), 0.0f, 1.0f);
    return static_cast<int>(std::round(t * static_cast<float>(steps)));
}

float PosToFloat(int pos, float lo, float hi, int steps) {
    float t = Clamp(static_cast<float>(pos) / static_cast<float>(std::max(1, steps)), 0.0f, 1.0f);
    return lo + t * (hi - lo);
}

} // namespace

SettingsWindow::~SettingsWindow() {
    Close();
}

bool SettingsWindow::RegisterWindowClass(HINSTANCE hInstance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = SettingsWndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kSettingsClassName;

    ATOM atom = RegisterClassExW(&wc);
    return atom != 0 || GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

void SettingsWindow::Show(HINSTANCE hInstance, const Settings& settings, const std::vector<MonitorInfo>& monitors, SettingsCallbacks cb) {
    settings_ = settings;
    monitors_ = monitors;
    callbacks_ = std::move(cb);

    if (IsOpen()) {
        SyncFromSettings(settings, monitors);
        ShowWindow(hwnd_, SW_RESTORE);
        SetForegroundWindow(hwnd_);
        return;
    }

    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_TAB_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);

    const int w = 540;
    const int h = 510;
    int sx = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int sy = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;

    hwnd_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_APPWINDOW,
        kSettingsClassName,
        L"DesktopSnow Settings",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        sx, sy, w, h,
        nullptr,
        nullptr,
        hInstance,
        this);

    if (!hwnd_) return;

    BuildControls();
    PushSettingsToControls();
    SwitchTab(0);

    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    SetForegroundWindow(hwnd_);
}

void SettingsWindow::Close() {
    if (hwnd_) {
        HWND h = hwnd_;
        hwnd_ = nullptr;
        DestroyWindow(h);
    }
    if (uiFont_) { DeleteObject(uiFont_); uiFont_ = nullptr; }
    if (boldFont_) { DeleteObject(boldFont_); boldFont_ = nullptr; }
    controls_.clear();
    sliders_.clear();
    monitorCheckboxes_.clear();
}

HWND SettingsWindow::AddControl(HWND h, int tab) {
    if (h) {
        if (uiFont_) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);
        controls_.push_back({h, tab});
    }
    return h;
}

void SettingsWindow::BuildControls() {
    controls_.clear();
    sliders_.clear();
    monitorCheckboxes_.clear();

    uiFont_ = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");
    boldFont_ = CreateFontW(-14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_SWISS, L"Segoe UI");

    tabCtrl_ = CreateWindowExW(0, WC_TABCONTROLW, L"",
        WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS,
        12, 10, 500, 448,
        hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(IDC_TAB)), nullptr, nullptr);
    SendMessageW(tabCtrl_, WM_SETFONT, reinterpret_cast<WPARAM>(uiFont_), TRUE);

    const wchar_t* tabs[] = {L"Display", L"Accumulation", L"Physics", L"Performance", L"General"};
    for (int i = 0; i < 5; ++i) {
        TCITEMW ti{};
        ti.mask = TCIF_TEXT;
        ti.pszText = const_cast<wchar_t*>(tabs[i]);
        TabCtrl_InsertItem(tabCtrl_, i, &ti);
    }

    auto makeCheck = [&](int tab, int id, const wchar_t* text, int x, int y, int w = 260) {
        return AddControl(CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | BS_AUTOCHECKBOX,
            x, y, w, 22, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), nullptr, nullptr), tab);
    };

    auto makeRadio = [&](int tab, int id, const wchar_t* text, int x, int y, int w, bool groupStart) {
        DWORD style = WS_CHILD | BS_AUTORADIOBUTTON | (groupStart ? WS_GROUP : 0);
        return AddControl(CreateWindowExW(0, L"BUTTON", text, style,
            x, y, w, 22, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), nullptr, nullptr), tab);
    };

    auto makeButton = [&](int tab, int id, const wchar_t* text, int x, int y, int w = 180, int h = 28) {
        return AddControl(CreateWindowExW(0, L"BUTTON", text,
            WS_CHILD | BS_PUSHBUTTON,
            x, y, w, h, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), nullptr, nullptr), tab);
    };

    auto makeLabel = [&](int tab, const wchar_t* text, int x, int y, int w, int h = 20, bool bold = false) {
        HWND lbl = AddControl(CreateWindowExW(0, L"STATIC", text,
            WS_CHILD, x, y, w, h, hwnd_, nullptr, nullptr, nullptr), tab);
        if (bold && boldFont_) SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(boldFont_), TRUE);
        return lbl;
    };

    auto makeSlider = [&](int tab, int id, const wchar_t* caption, int y, float lo, float hi, int steps, const wchar_t* fmt) {
        makeLabel(tab, caption, 28, y + 2, 175, 20);
        HWND sld = AddControl(CreateWindowExW(0, TRACKBAR_CLASSW, L"",
            WS_CHILD | TBS_HORZ | TBS_NOTICKS,
            208, y, 215, 24, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(id)), nullptr, nullptr), tab);
        SendMessageW(sld, TBM_SETRANGE, TRUE, MAKELONG(0, steps));
        HWND val = makeLabel(tab, L"", 428, y + 2, 70, 20);
        sliders_.push_back({sld, val, id, lo, hi, steps, fmt});
    };

    // ===== TAB 0: DISPLAY =====
    chkDisplayEnabled_ = makeCheck(0, IDC_CHK_DISPLAY_ENABLED, L"Enable Snowfall", 28, 48, 220);
    makeLabel(0, L"Monitor Selection:", 28, 78, 160, 20, true);
    radAllMonitors_ = makeRadio(0, IDC_RAD_ALL_MONITORS, L"All Monitors", 160, 76, 120, true);
    radSelMonitors_ = makeRadio(0, IDC_RAD_SEL_MONITORS, L"Selected Monitors", 290, 76, 160, false);

    RebuildMonitorCheckboxes();

    makeSlider(0, IDC_SLD_DENSITY, L"Snowfall Density", 232, 0.1f, 3.0f, 58, L"%.2fx");
    makeSlider(0, IDC_SLD_SIZE,    L"Snowflake Size",   268, 0.5f, 2.5f, 40, L"%.2fx");
    makeSlider(0, IDC_SLD_SPEED,   L"Falling Speed",    304, 0.3f, 2.5f, 44, L"%.2fx");
    makeSlider(0, IDC_SLD_WIND,    L"Wind Strength",    340, -2.0f, 2.0f, 80, L"%+.2f");
    chkRandomWind_ = makeCheck(0, IDC_CHK_RANDOM_WIND, L"Random Shifting Wind Direction (left && right gusts)", 28, 376, 420);

    // ===== TAB 1: ACCUMULATION =====
    chkAccumEnabled_   = makeCheck(1, IDC_CHK_ACCUM_ENABLED,   L"Enable Snow Accumulation on Taskbar && Title Bars", 28, 46, 420);
    chkUnlimitedDepth_ = makeCheck(1, IDC_CHK_UNLIMITED_DEPTH, L"Unlimited Snow Depth (pile up to top of screen)", 28, 72, 420);
    makeSlider(1, IDC_SLD_ACCUM_SPEED,  L"Accumulation Speed",    106, 0.1f, 3.0f, 58, L"%.2fx");
    makeSlider(1, IDC_SLD_MAX_DEPTH,    L"Max Taskbar Depth",     138, 10.0f, 400.0f, 390, L"%.0f px");
    makeSlider(1, IDC_SLD_WIN_DEPTH,    L"Max Window Bar Depth",  170, 6.0f, 160.0f, 154, L"%.0f px");
    chkShovelMode_     = makeCheck(1, IDC_CHK_SHOVEL_MODE,     L"Shovel Mode (Left-drag to delete snow && snowballs)", 28, 206, 430);
    makeSlider(1, IDC_SLD_SHOVEL_WIDTH, L"Shovel Width",          238, 24.0f, 90.0f, 66, L"%.0f px");
    makeSlider(1, IDC_SLD_FP_RADIUS,    L"Fireplace Heat Radius", 272, 100.0f, 500.0f, 80, L"%.0f px");
    makeSlider(1, IDC_SLD_FP_MELT,      L"Fireplace Melt Speed",  306, 0.3f, 3.0f, 54, L"%.2fx");
    makeButton(1, IDC_BTN_ADD_FIREPLACE,    L"Add Fireplace",          28, 352, 145, 28);
    makeButton(1, IDC_BTN_CLEAR_FIREPLACES, L"Remove Fireplaces",     184, 352, 150, 28);
    makeButton(1, IDC_BTN_CLEAR_SNOW,       L"Clear All Snow",        344, 352, 145, 28);

    // ===== TAB 2: PHYSICS =====
    makeSlider(2, IDC_SLD_COLLECT_SENS, L"Collection Sensitivity",  54,  0.3f, 3.0f, 54, L"%.2fx");
    makeSlider(2, IDC_SLD_THROW_STR,    L"Throwing Strength",       92,  0.3f, 2.5f, 44, L"%.2fx");
    makeSlider(2, IDC_SLD_GRAVITY,      L"Gravity",                 130, 200.0f, 1600.0f, 70, L"%.0f");
    makeSlider(2, IDC_SLD_RESTITUTION,  L"Bouncing Intensity",      168, 0.0f, 0.8f, 40, L"%.2f");
    makeSlider(2, IDC_SLD_BREAK_THRESH, L"Breaking Threshold",      206, 350.0f, 1800.0f, 58, L"%.0f");
    chkDecorations_ = makeCheck(2, IDC_CHK_DECORATIONS, L"Enable Snowman Decorations (hat, scarf, carrot nose, arms)", 28, 250, 450);
    makeButton(2, IDC_BTN_CLEAR_BALLS, L"Clear Snowballs && Snowmen", 28, 290, 220, 30);

    // ===== TAB 3: PERFORMANCE =====
    makeSlider(3, IDC_SLD_FPS_LIMIT,      L"FPS Limit",              54, 15.0f, 144.0f, 129, L"%.0f FPS");
    makeSlider(3, IDC_SLD_PARTICLE_LIMIT, L"Particle Limit / Mon",   94, 50.0f, 1500.0f, 145, L"%.0f");
    chkLowResource_     = makeCheck(3, IDC_CHK_LOW_RESOURCE,     L"Low-Resource Mode (30 FPS cap, reduced particles)", 28, 140, 420);
    chkAdaptiveIdle_    = makeCheck(3, IDC_CHK_ADAPTIVE_IDLE,    L"Reduce Frame Rate Automatically When Idle", 28, 170, 420);
    chkPauseFullscreen_ = makeCheck(3, IDC_CHK_PAUSE_FULLSCREEN, L"Disable Overlay on Maximized && Fullscreen Apps", 28, 200, 420);

    makeLabel(3, L"Live Performance Telemetry:", 28, 245, 250, 20, true);
    lblLiveStats_ = AddControl(CreateWindowExW(0, L"STATIC", L"Collecting metrics...",
        WS_CHILD, 28, 270, 460, 110, hwnd_, reinterpret_cast<HMENU>(static_cast<intptr_t>(IDC_LBL_STATS)), nullptr, nullptr), 3);

    // ===== TAB 4: GENERAL =====
    chkStartup_      = makeCheck(4, IDC_CHK_STARTUP, L"Start DesktopSnow Automatically with Windows", 28, 52, 420);
    chkPersistScene_ = makeCheck(4, IDC_CHK_PERSIST, L"Save && Restore Snowmen and Snow Between Launches", 28, 82, 430);

    btnPauseResume_ = makeButton(4, IDC_BTN_PAUSE_RESUME, L"Pause Simulation", 28, 124, 185, 30);
    makeButton(4, IDC_BTN_RESET_ENV,      L"Reset Environment", 228, 124, 185, 30);
    makeButton(4, IDC_BTN_RESET_DEFAULTS, L"Restore Default Settings", 28, 166, 185, 30);
    makeButton(4, IDC_BTN_EXIT_APP,       L"Exit DesktopSnow", 228, 166, 185, 30);

    makeLabel(4, L"Interactive Controls:", 28, 222, 220, 20, true);
    makeLabel(4,
        L"• Left-click && drag on accumulated snow: Collect && roll a snowball\n"
        L"• Left-click && drag a snowball: Roll larger or lift && stack into a snowman\n"
        L"• Right-click && drag backwards (or Shift+Left-drag): Aim && throw snowball\n"
        L"• Press Esc while aiming: Cancel throw\n"
        L"• Stack 3 snowballs (large -> medium -> small) to build a decorated snowman!",
        28, 248, 465, 130);
}

void SettingsWindow::RebuildMonitorCheckboxes() {
    for (HWND h : monitorCheckboxes_) {
        DestroyWindow(h);
    }
    monitorCheckboxes_.clear();
    controls_.erase(std::remove_if(controls_.begin(), controls_.end(), [](const ControlInfo& ci) {
        return !IsWindow(ci.hwnd);
    }), controls_.end());

    int y = 106;
    const size_t maxShown = std::min<size_t>(monitors_.size(), 4);
    for (size_t i = 0; i < maxShown; ++i) {
        const auto& m = monitors_[i];
        wchar_t buf[160];
        std::swprintf(buf, std::size(buf), L"%s (%dx%d, %s, %u%% DPI%s)",
            m.deviceName.c_str(),
            m.Width(), m.Height(),
            m.isPortrait ? L"Portrait" : L"Landscape",
            static_cast<unsigned int>(std::round(m.scaleFactor * 100.0f)),
            m.isPrimary ? L", Primary" : L"");

        HWND cb = AddControl(CreateWindowExW(0, L"BUTTON", buf,
            WS_CHILD | BS_AUTOCHECKBOX,
            40, y, 450, 22, hwnd_,
            reinterpret_cast<HMENU>(static_cast<intptr_t>(IDC_MON_CHECK_BASE + static_cast<int>(i))),
            nullptr, nullptr), 0);
        monitorCheckboxes_.push_back(cb);
        y += 26;
    }
}

void SettingsWindow::SwitchTab(int tabIndex) {
    currentTab_ = Clamp(tabIndex, 0, 4);
    if (tabCtrl_) TabCtrl_SetCurSel(tabCtrl_, currentTab_);

    for (const auto& ci : controls_) {
        if (!IsWindow(ci.hwnd)) continue;
        ShowWindow(ci.hwnd, (ci.tab == currentTab_) ? SW_SHOW : SW_HIDE);
    }
}

void SettingsWindow::UpdateSliderLabel(const SliderBinding& sb) {
    if (!sb.slider || !sb.valueLabel) return;
    int pos = static_cast<int>(SendMessageW(sb.slider, TBM_GETPOS, 0, 0));
    float val = PosToFloat(pos, sb.minVal, sb.maxVal, sb.steps);
    wchar_t buf[64];
    std::swprintf(buf, std::size(buf), sb.fmt, val);
    SetWindowTextW(sb.valueLabel, buf);
}

void SettingsWindow::PushSettingsToControls() {
    if (!hwnd_) return;
    updatingControls_ = true;

    SendMessageW(chkDisplayEnabled_, BM_SETCHECK, settings_.display.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkRandomWind_, BM_SETCHECK, settings_.display.randomWind ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(radAllMonitors_, BM_SETCHECK, settings_.display.monitorMode == MonitorMode::All ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(radSelMonitors_, BM_SETCHECK, settings_.display.monitorMode == MonitorMode::Selected ? BST_CHECKED : BST_UNCHECKED, 0);

    for (size_t i = 0; i < monitorCheckboxes_.size() && i < monitors_.size(); ++i) {
        const auto& name = monitors_[i].deviceName;
        auto it = settings_.display.monitorEnabled.find(name);
        bool checked = (it != settings_.display.monitorEnabled.end()) ? it->second : true;
        SendMessageW(monitorCheckboxes_[i], BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
        EnableWindow(monitorCheckboxes_[i], settings_.display.enabled ? TRUE : FALSE);
    }

    SendMessageW(chkAccumEnabled_, BM_SETCHECK, settings_.accumulation.enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkUnlimitedDepth_, BM_SETCHECK, settings_.accumulation.unlimitedDepth ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkShovelMode_, BM_SETCHECK, settings_.accumulation.shovelMode ? BST_CHECKED : BST_UNCHECKED, 0);
    EnableWindow(chkUnlimitedDepth_, settings_.accumulation.enabled ? TRUE : FALSE);
    bool depthSlidersEnabled = settings_.accumulation.enabled && !settings_.accumulation.unlimitedDepth;
    for (const auto& sb : sliders_) {
        if (sb.controlId == IDC_SLD_MAX_DEPTH || sb.controlId == IDC_SLD_WIN_DEPTH) {
            EnableWindow(sb.slider, depthSlidersEnabled ? TRUE : FALSE);
        }
    }
    SendMessageW(chkDecorations_, BM_SETCHECK, settings_.physics.snowmanDecorations ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkLowResource_, BM_SETCHECK, settings_.performance.lowResourceMode ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkAdaptiveIdle_, BM_SETCHECK, settings_.performance.adaptiveIdleFps ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkPauseFullscreen_, BM_SETCHECK, settings_.performance.pauseOnFullscreen ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkStartup_, BM_SETCHECK, settings_.general.startWithWindows ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(chkPersistScene_, BM_SETCHECK, settings_.general.persistScene ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextW(btnPauseResume_, settings_.general.paused ? L"Resume Simulation" : L"Pause Simulation");

    auto setSlider = [&](int id, float v) {
        for (const auto& sb : sliders_) {
            if (sb.controlId == id) {
                SendMessageW(sb.slider, TBM_SETPOS, TRUE, FloatToPos(v, sb.minVal, sb.maxVal, sb.steps));
                UpdateSliderLabel(sb);
                break;
            }
        }
    };

    setSlider(IDC_SLD_DENSITY, settings_.display.snowfallDensity);
    setSlider(IDC_SLD_SIZE, settings_.display.snowflakeSize);
    setSlider(IDC_SLD_SPEED, settings_.display.fallingSpeed);
    setSlider(IDC_SLD_WIND, settings_.display.windStrength);
    setSlider(IDC_SLD_ACCUM_SPEED, settings_.accumulation.accumulationSpeed);
    setSlider(IDC_SLD_MAX_DEPTH, settings_.accumulation.maxSnowDepth);
    setSlider(IDC_SLD_WIN_DEPTH, settings_.accumulation.windowMaxSnowDepth);
    setSlider(IDC_SLD_SHOVEL_WIDTH, settings_.accumulation.shovelWidth);
    setSlider(IDC_SLD_FP_RADIUS, settings_.accumulation.fireplaceHeatRadius);
    setSlider(IDC_SLD_FP_MELT, settings_.accumulation.fireplaceMeltSpeed);
    setSlider(IDC_SLD_COLLECT_SENS, settings_.physics.collectionSensitivity);
    setSlider(IDC_SLD_THROW_STR, settings_.physics.throwingStrength);
    setSlider(IDC_SLD_GRAVITY, settings_.physics.gravity);
    setSlider(IDC_SLD_RESTITUTION, settings_.physics.restitution);
    setSlider(IDC_SLD_BREAK_THRESH, settings_.physics.breakThreshold);
    setSlider(IDC_SLD_FPS_LIMIT, static_cast<float>(settings_.performance.fpsLimit));
    setSlider(IDC_SLD_PARTICLE_LIMIT, static_cast<float>(settings_.performance.particleLimit));

    updatingControls_ = false;
}

void SettingsWindow::ApplyControlsToSettings() {
    if (updatingControls_ || !hwnd_) return;

    settings_.display.enabled = (SendMessageW(chkDisplayEnabled_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.display.randomWind = (SendMessageW(chkRandomWind_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.display.monitorMode = (SendMessageW(radSelMonitors_, BM_GETCHECK, 0, 0) == BST_CHECKED)
        ? MonitorMode::Selected : MonitorMode::All;

    for (size_t i = 0; i < monitorCheckboxes_.size() && i < monitors_.size(); ++i) {
        bool checked = (SendMessageW(monitorCheckboxes_[i], BM_GETCHECK, 0, 0) == BST_CHECKED);
        settings_.display.monitorEnabled[monitors_[i].deviceName] = checked;
    }

    settings_.accumulation.enabled = (SendMessageW(chkAccumEnabled_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.accumulation.unlimitedDepth = (SendMessageW(chkUnlimitedDepth_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.accumulation.shovelMode = (SendMessageW(chkShovelMode_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.physics.snowmanDecorations = (SendMessageW(chkDecorations_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.performance.lowResourceMode = (SendMessageW(chkLowResource_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.performance.adaptiveIdleFps = (SendMessageW(chkAdaptiveIdle_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.performance.pauseOnFullscreen = (SendMessageW(chkPauseFullscreen_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.general.startWithWindows = (SendMessageW(chkStartup_, BM_GETCHECK, 0, 0) == BST_CHECKED);
    settings_.general.persistScene = (SendMessageW(chkPersistScene_, BM_GETCHECK, 0, 0) == BST_CHECKED);

    auto getSlider = [&](int id, float& dst) {
        for (const auto& sb : sliders_) {
            if (sb.controlId == id) {
                int pos = static_cast<int>(SendMessageW(sb.slider, TBM_GETPOS, 0, 0));
                dst = PosToFloat(pos, sb.minVal, sb.maxVal, sb.steps);
                UpdateSliderLabel(sb);
                break;
            }
        }
    };

    getSlider(IDC_SLD_DENSITY, settings_.display.snowfallDensity);
    getSlider(IDC_SLD_SIZE, settings_.display.snowflakeSize);
    getSlider(IDC_SLD_SPEED, settings_.display.fallingSpeed);
    getSlider(IDC_SLD_WIND, settings_.display.windStrength);
    getSlider(IDC_SLD_ACCUM_SPEED, settings_.accumulation.accumulationSpeed);
    getSlider(IDC_SLD_MAX_DEPTH, settings_.accumulation.maxSnowDepth);
    getSlider(IDC_SLD_WIN_DEPTH, settings_.accumulation.windowMaxSnowDepth);
    getSlider(IDC_SLD_SHOVEL_WIDTH, settings_.accumulation.shovelWidth);
    getSlider(IDC_SLD_FP_RADIUS, settings_.accumulation.fireplaceHeatRadius);
    getSlider(IDC_SLD_FP_MELT, settings_.accumulation.fireplaceMeltSpeed);
    getSlider(IDC_SLD_COLLECT_SENS, settings_.physics.collectionSensitivity);
    getSlider(IDC_SLD_THROW_STR, settings_.physics.throwingStrength);
    getSlider(IDC_SLD_GRAVITY, settings_.physics.gravity);
    getSlider(IDC_SLD_RESTITUTION, settings_.physics.restitution);
    getSlider(IDC_SLD_BREAK_THRESH, settings_.physics.breakThreshold);

    float fpsF = static_cast<float>(settings_.performance.fpsLimit);
    getSlider(IDC_SLD_FPS_LIMIT, fpsF);
    settings_.performance.fpsLimit = static_cast<int>(std::round(fpsF));

    float partF = static_cast<float>(settings_.performance.particleLimit);
    getSlider(IDC_SLD_PARTICLE_LIMIT, partF);
    settings_.performance.particleLimit = static_cast<int>(std::round(partF));

    settings_.ClampAll();

    if (callbacks_.onSettingsChanged) {
        callbacks_.onSettingsChanged(settings_);
    }
}

void SettingsWindow::SyncFromSettings(const Settings& settings, const std::vector<MonitorInfo>& monitors) {
    bool monsChanged = (monitors.size() != monitors_.size());
    settings_ = settings;
    monitors_ = monitors;
    if (!hwnd_) return;
    if (monsChanged) {
        RebuildMonitorCheckboxes();
        SwitchTab(currentTab_);
    }
    PushSettingsToControls();
}

void SettingsWindow::UpdateStats(const RuntimeStats& stats) {
    if (!hwnd_ || !lblLiveStats_) return;
    wchar_t buf[320];
    std::swprintf(buf, std::size(buf),
        L"Frame Rate: %.1f FPS\n"
        L"Active Monitors: %d  (Suppressed by Maximized/Fullscreen: %d)\n"
        L"Active Snowflakes: %zu\n"
        L"Snowballs: %zu   |   Snowmen: %zu\n"
        L"Memory Working Set: %.1f MB",
        stats.measuredFps,
        stats.activeMonitors,
        stats.suppressedMonitors,
        stats.totalParticles,
        stats.totalSnowballs,
        stats.totalSnowmen,
        stats.memoryMb);
    SetWindowTextW(lblLiveStats_, buf);
}

LRESULT SettingsWindow::HandleMessage(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_NOTIFY: {
            auto* nm = reinterpret_cast<NMHDR*>(lParam);
            if (nm && nm->idFrom == IDC_TAB && nm->code == TCN_SELCHANGE) {
                SwitchTab(TabCtrl_GetCurSel(tabCtrl_));
                return 0;
            }
            break;
        }

        case WM_HSCROLL:
            ApplyControlsToSettings();
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == IDC_BTN_CLEAR_SNOW) {
                if (callbacks_.onClearSnow) callbacks_.onClearSnow();
                return 0;
            }
            if (id == IDC_BTN_ADD_FIREPLACE) {
                if (callbacks_.onAddFireplace) callbacks_.onAddFireplace();
                return 0;
            }
            if (id == IDC_BTN_CLEAR_FIREPLACES) {
                if (callbacks_.onClearFireplaces) callbacks_.onClearFireplaces();
                return 0;
            }
            if (id == IDC_BTN_CLEAR_BALLS) {
                if (callbacks_.onClearBalls) callbacks_.onClearBalls();
                return 0;
            }
            if (id == IDC_BTN_PAUSE_RESUME) {
                if (callbacks_.onTogglePause) callbacks_.onTogglePause();
                return 0;
            }
            if (id == IDC_BTN_RESET_ENV) {
                if (callbacks_.onResetEnvironment) callbacks_.onResetEnvironment();
                return 0;
            }
            if (id == IDC_BTN_RESET_DEFAULTS) {
                if (callbacks_.onResetDefaults) callbacks_.onResetDefaults();
                return 0;
            }
            if (id == IDC_BTN_EXIT_APP) {
                if (callbacks_.onExitApp) callbacks_.onExitApp();
                return 0;
            }
            if (HIWORD(wParam) == BN_CLICKED) {
                ApplyControlsToSettings();
                return 0;
            }
            break;
        }

        case WM_CLOSE:
            Close();
            return 0;

        case WM_DESTROY:
            hwnd_ = nullptr;
            return 0;

        default:
            break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace desktopsnow
