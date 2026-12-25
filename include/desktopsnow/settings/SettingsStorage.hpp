#pragma once

#include "desktopsnow/settings/Settings.hpp"

#include <filesystem>
#include <string>

namespace desktopsnow {

class SettingsStorage {
public:
    static std::filesystem::path GetAppDataDirectory();
    static std::filesystem::path GetSettingsPath();
    static std::filesystem::path GetSceneStatePath();

    static bool LoadSettings(Settings& outSettings, const std::filesystem::path& path = GetSettingsPath());
    static bool SaveSettings(const Settings& settings, const std::filesystem::path& path = GetSettingsPath());

    static std::string SerializeSettings(const Settings& settings);
    static bool DeserializeSettings(const std::string& json, Settings& outSettings);

    static bool LoadSceneState(SavedSceneState& outState, const std::filesystem::path& path = GetSceneStatePath());
    static bool SaveSceneState(const SavedSceneState& state, const std::filesystem::path& path = GetSceneStatePath());

    static std::string SerializeSceneState(const SavedSceneState& state);
    static bool DeserializeSceneState(const std::string& json, SavedSceneState& outState);
};

} // namespace desktopsnow
