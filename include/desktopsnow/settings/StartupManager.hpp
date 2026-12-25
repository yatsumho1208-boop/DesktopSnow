#pragma once

namespace desktopsnow {

class StartupManager {
public:
    static bool IsEnabled();
    static bool SetEnabled(bool enabled);
};

} // namespace desktopsnow
