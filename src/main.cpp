#include "desktopsnow/application/Application.hpp"
#include "desktopsnow/core/Logger.hpp"

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <objbase.h>
#include <shellapi.h>
#include <windows.h>

namespace {

void EnablePerMonitorDpiV2() {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (!user32) return;
    using SetDpiCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
    auto fn = reinterpret_cast<SetDpiCtxFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
    if (fn) {
        fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    }
}

desktopsnow::LaunchOptions ParseCommandLine() {
    desktopsnow::LaunchOptions opts;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return opts;

    for (int i = 1; i < argc; ++i) {
        if (std::wcscmp(argv[i], L"--smoke-test") == 0) {
            opts.smokeTest = true;
            if (i + 1 < argc) {
                double sec = std::wcstod(argv[i + 1], nullptr);
                if (sec > 0.5 && sec <= 120.0) {
                    opts.smokeTestSeconds = sec;
                    ++i;
                }
            }
        } else if (std::wcscmp(argv[i], L"--settings") == 0) {
            opts.openSettingsOnStart = true;
        }
    }

    LocalFree(argv);
    return opts;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int) {
    EnablePerMonitorDpiV2();
    HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

    auto opts = ParseCommandLine();
    if (opts.smokeTest) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            FILE* f = nullptr;
            freopen_s(&f, "CONOUT$", "w", stdout);
            freopen_s(&f, "CONOUT$", "w", stderr);
        }
    }

    desktopsnow::Application app;
    int exitCode = 0;
    if (app.Initialize(hInstance, opts)) {
        exitCode = app.Run();
        app.Shutdown();
    } else {
        exitCode = opts.smokeTest ? 1 : 0;
    }

    if (SUCCEEDED(comHr)) {
        CoUninitialize();
    }
    return exitCode;
}
