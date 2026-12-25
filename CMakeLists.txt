cmake_minimum_required(VERSION 3.20)
project(DesktopSnow VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT WIN32)
    message(FATAL_ERROR "DesktopSnow is a native Windows application.")
endif()

add_compile_definitions(
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _WIN32_WINNT=0x0A00
    WINVER=0x0A00
)

# Reusable core library (unit-testable without a GUI loop)
add_library(desktopsnow_core STATIC
    src/settings/SettingsStorage.cpp
    src/settings/StartupManager.cpp
    src/windows/MonitorManager.cpp
    src/windows/WindowTracker.cpp
    src/windows/SurfaceExtractor.cpp
    src/snow/SnowParticlePool.cpp
    src/snow/SnowAccumulation.cpp
    src/physics/PhysicsWorld.cpp
    src/input/InputController.cpp
)

target_include_directories(desktopsnow_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(desktopsnow_core PUBLIC
    user32
    gdi32
    dwmapi
    shcore
    shell32
    advapi32
    ole32
)

if(MSVC)
    target_compile_options(desktopsnow_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(desktopsnow_core PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
endif()

# Enable resource compilation (manifest + version info)
enable_language(RC)

add_executable(DesktopSnow WIN32
    src/main.cpp
    src/windows/TrayIcon.cpp
    src/rendering/D3DDeviceContext.cpp
    src/rendering/OverlayWindow.cpp
    src/rendering/MonitorRenderer.cpp
    src/ui/SettingsWindow.cpp
    src/application/MonitorSimulation.cpp
    src/application/Application.cpp
    assets/app.rc
)

target_link_libraries(DesktopSnow PRIVATE
    desktopsnow_core
    d2d1
    d3d11
    dxgi
    dwrite
    comctl32
    uxtheme
    windowscodecs
    psapi
)

if(MSVC)
    target_compile_options(DesktopSnow PRIVATE /W4 /permissive- /utf-8)
    # Manifest is embedded via assets/app.rc
    target_link_options(DesktopSnow PRIVATE /MANIFEST:NO)
else()
    target_compile_options(DesktopSnow PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
    # Ensure fully standalone Windows executable without external MinGW/LLVM runtime DLLs
    target_link_options(DesktopSnow PRIVATE
        -municode
        -static
        -static-libgcc
        -static-libstdc++
    )
    # In MinGW toolchains, windres handles assets/app.rc and embeds the manifest.
endif()

# Copy default config next to executable for reference
add_custom_command(TARGET DesktopSnow POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:DesktopSnow>/config
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/config/default_settings.json
        $<TARGET_FILE_DIR:DesktopSnow>/config/default_settings.json
)

# Unit tests
enable_testing()

add_executable(DesktopSnowTests
    tests/test_physics_and_snow.cpp
)

target_link_libraries(DesktopSnowTests PRIVATE
    desktopsnow_core
)

if(MSVC)
    target_compile_options(DesktopSnowTests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(DesktopSnowTests PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
    target_link_options(DesktopSnowTests PRIVATE -static -static-libgcc -static-libstdc++)
endif()

add_test(NAME DesktopSnowCoreTests COMMAND DesktopSnowTests)
