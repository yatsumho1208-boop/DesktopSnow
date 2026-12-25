#pragma once

#include <windows.h>

namespace desktopsnow {

constexpr UINT WM_TRAYICON_CALLBACK = WM_APP + 10;

enum TrayMenuId : UINT {
    ID_TRAY_SETTINGS = 1001,
    ID_TRAY_PAUSE_RESUME = 1002,
    ID_TRAY_CLEAR_SNOW = 1003,
    ID_TRAY_CLEAR_BALLS = 1004,
    ID_TRAY_SAVE_SCENE = 1005,
    ID_TRAY_RESET_ENV = 1006,
    ID_TRAY_STARTUP = 1007,
    ID_TRAY_EXIT = 1008,
    ID_TRAY_SHOVEL_MODE = 1009,
    ID_TRAY_ADD_FIREPLACE = 1010,
    ID_TRAY_CLEAR_FIREPLACES = 1011
};

class TrayIcon {
public:
    TrayIcon();
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool Create(HWND ownerHwnd);
    void Remove();
    void RestoreAfterExplorerRestart();

    UINT GetTaskbarCreatedMessage() const { return taskbarCreatedMsg_; }

    void ShowContextMenu(bool paused, bool startWithWindows, bool shovelMode);
    void ShowBalloon(const wchar_t* title, const wchar_t* message);

private:
    HICON CreateSnowflakeIcon();

    HWND ownerHwnd_ = nullptr;
    HICON icon_ = nullptr;
    UINT taskbarCreatedMsg_ = 0;
    bool added_ = false;
};

} // namespace desktopsnow
