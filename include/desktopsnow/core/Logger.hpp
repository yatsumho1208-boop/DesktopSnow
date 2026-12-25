#pragma once

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <shlobj.h>
#include <sstream>
#include <string>
#include <windows.h>

namespace desktopsnow {

enum class LogLevel {
    Info,
    Warn,
    Error
};

class Logger {
public:
    static Logger& Instance() {
        static Logger instance;
        return instance;
    }

    void Initialize(bool echoToConsole = false) {
        std::lock_guard<std::mutex> lock(mutex_);
        echoToConsole_ = echoToConsole;
        if (initialized_) return;
        initialized_ = true;

        PWSTR appData = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appData)) && appData) {
            std::filesystem::path dir(appData);
            CoTaskMemFree(appData);
            dir /= L"DesktopSnow";
            std::error_code ec;
            std::filesystem::create_directories(dir, ec);
            logPath_ = dir / L"desktopsnow.log";
        }
    }

    void SetEchoToConsole(bool echo) {
        std::lock_guard<std::mutex> lock(mutex_);
        echoToConsole_ = echo;
    }

    void Log(LogLevel level, const std::string& msg) {
        std::lock_guard<std::mutex> lock(mutex_);
        SYSTEMTIME st{};
        GetLocalTime(&st);

        const char* tag = "INFO";
        if (level == LogLevel::Warn) tag = "WARN";
        else if (level == LogLevel::Error) tag = "ERR ";

        char header[64];
        std::snprintf(header, sizeof(header), "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [%s] ",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, tag);

        std::string line = std::string(header) + msg + "\n";
        OutputDebugStringA(line.c_str());

        if (echoToConsole_) {
            std::fwrite(line.data(), 1, line.size(), stdout);
            std::fflush(stdout);
        }

        if (!logPath_.empty()) {
            std::ofstream out(logPath_, std::ios::app | std::ios::binary);
            if (out) {
                out.write(line.data(), static_cast<std::streamsize>(line.size()));
            }
        }
    }

    std::filesystem::path LogPath() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return logPath_;
    }

private:
    Logger() = default;
    mutable std::mutex mutex_;
    std::filesystem::path logPath_;
    bool initialized_ = false;
    bool echoToConsole_ = false;
};

inline void LogInfo(const std::string& msg) { Logger::Instance().Log(LogLevel::Info, msg); }
inline void LogWarn(const std::string& msg) { Logger::Instance().Log(LogLevel::Warn, msg); }
inline void LogError(const std::string& msg) { Logger::Instance().Log(LogLevel::Error, msg); }

inline std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

inline std::wstring Utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
    return out;
}

} // namespace desktopsnow
