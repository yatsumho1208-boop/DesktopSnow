# DesktopSnow — Desktop Snowfall & Interactive Snowman Simulator

A lightweight, native Windows (Windows 10 / 11) application written in **C++20**, **Win32 API**, **Direct2D 1.1**, **DirectWrite**, and **DirectComposition**. It renders realistic snowfall across multiple monitors (including mixed DPI and portrait displays), accumulates deformable snow on the Windows taskbar and visible application title bars, and lets you roll, throw, shatter, shovel, melt, and stack snowballs into decorated snowmen.

---

## Features

- **Multi-Monitor & Portrait Support:** Automatically detects monitors, negative desktop coordinates, portrait/landscape orientation, and per-monitor DPI scaling. Independent simulation regions with live hot-plug handling (`WM_DISPLAYCHANGE` / `WM_DPICHANGED`).
- **Windows Application Awareness:** Event-driven tracking (`SetWinEventHook`) with `DWMWA_CLOAKED`, `DWMWA_EXTENDED_FRAME_BOUNDS`, Windows 11 rounded-corner insets, and Z-order occlusion clipping. Maximized and fullscreen apps suppress snowfall and overlays only on the affected monitor.
- **Window Side-Border Blocking & Drag-Shedding:** Falling snow slides down the outside borders of windowed applications instead of crossing inside. Minimizing, closing, shrinking, or dragging/shaking a window sheds accumulated snow as gravity-driven clumps and knocks loose resting snowballs.
- **Realistic Snowfall & Random Shifting Wind:** Pre-allocated 1,500-flake/monitor particle pool with 4 procedural crystal sprites, depth layers, smooth interpolation, and optional cohesive random shifting wind gusts across all monitors.
- **Deformable & Unlimited Snow Accumulation:** Volume-conserving 1D heightfields with angle-of-repose relaxation, configurable higher depth caps (Taskbar up to `400 px`, Window bars up to `160 px`), and an **Unlimited Snow Depth** toggle.
- **Interactive Snowballs & Unlimited Growth:**
  - **Gradual Rolling Collection:** Shaves a thin top ribbon across the bottom contact patch proportional to horizontal distance rolled—never vacuums an entire pile at once.
  - **Clean Placement ON Snow:** Snowballs rest on top of deep drifts and never dip across the taskbar; gently placing a ball downward eats zero snow.
  - **Infinite Max Radius & Live Size Badge:** Grow snowballs from `Tiny` → `Small (Head)` → `Medium (Body)` → `Large (Base)` → `Giant` → `Mega` → `Colossal` with a live pixel-diameter badge and rolling progress arc.
  - **Slingshot & Flick Throwing:** Right-drag (or `Shift + Left-drag`) backwards with trajectory preview, or briskly flick with Left-drag.
  - **Universal Object Breaking:** High-speed impacts shatter snowballs against window tops, side/bottom walls, taskbar/floor, monitor edges, and other snowballs—dropping **size-proportional falling snow clumps** that build piles below.
  - **Cross-Monitor Movement:** Roll, throw, or live-drag snowballs (and fireplaces) seamlessly across shared edges of active monitors.
- **Snowman Construction:** Stack 3 balanced snowballs to form a stable snowman with optional decorations (coal eyes & smile, carrot nose, buttons, twig arms, scarf, and tilted top hat). Poorly balanced stacks topple naturally, and thrown snowballs knock them apart.
- **Snow Shovel Tool:** Toggle **Shovel Mode** from the tray menu or Settings to delete snow cleanly to `0 px` and clear snowballs/snowmen with a tilted Direct2D shovel cursor.
- **Placeable Desktop Fireplaces:** Add movable, animated brick fireplaces that emit flickering flames, amber glow, and rising embers—melting snow with quadratic distance falloff, shrinking nearby snowballs with steam wisps, and evaporating falling snowflakes.
- **Persistent Scene State & Settings:** Zero-dependency JSON storage saves preferences, snow piles, snowballs, snowmen, and fireplaces across launches under `%APPDATA%\DesktopSnow\`.

---

## Architecture & Module Map

```text
DesktopSnow/
├── CMakeLists.txt                   # CMake 3.20+ build (desktopsnow_core + DesktopSnow + DesktopSnowTests)
├── .clangd                          # clangd compilation database config (build/)
├── assets/
│   ├── app.manifest                 # Per-Monitor DPI v2 + Common Controls v6 manifest
│   ├── desktopsnow.ico              # Multi-size (16/32/48/256) snowflake app icon
│   └── app.rc                       # Embedded manifest, icon, and VERSIONINFO resource
├── config/
│   └── default_settings.json        # Reference default settings
├── scripts/
│   └── ManageStartMenuShortcut.ps1  # Install/remove Start Menu shortcut for Windows Search
├── include/desktopsnow/
│   ├── core/                        # ComPtr, Logger, Math, Types
│   ├── settings/                    # Settings, SettingsStorage (JSON), StartupManager
│   ├── windows/                     # MonitorManager, WindowTracker, SurfaceExtractor, TrayIcon
│   ├── snow/                        # SnowParticlePool, SnowAccumulation
│   ├── physics/                     # Snowball, Fireplace, SpatialGrid, PhysicsWorld
│   ├── input/                       # InputController
│   ├── rendering/                   # D3DDeviceContext, OverlayWindow, MonitorRenderer
│   ├── ui/                          # SettingsWindow (5-tab native Win32 dialog)
│   └── application/                 # MonitorSimulation, Application
├── src/                             # Module implementations + main.cpp
├── tests/
│   └── test_physics_and_snow.cpp    # 47 unit tests (CTest: DesktopSnowCoreTests)
└── README.md
```

---

## Dependencies & Build Instructions

### Requirements
- Windows 10 (build 1809+) or Windows 11 (64-bit)
- Direct3D 11-capable GPU (WARP software fallback supported)
- CMake 3.20+
- A C++20 Windows compiler:
  - **Option A:** LLVM-MinGW UCRT (Clang 23+) + Ninja
  - **Option B:** Visual Studio 2022 (MSVC v143+) with *Desktop development with C++*

### Build with Clang (LLVM-MinGW) + Ninja
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_RC_COMPILER=windres
cmake --build build -j
```

### Build with Visual Studio 2022 (MSVC)
```powershell
cmake -S . -B build-msvc -G "Visual Studio 17 2022" -A x64
cmake --build build-msvc --config Release
```

### Run Unit Tests
```powershell
ctest --test-dir build --output-on-failure
```

---

## Installation & Usage

1. Download `DesktopSnow-win-x64.zip` from GitHub Releases (or build locally) and extract it, then run `DesktopSnow.exe`.
2. Optional — add to the **Windows Search bar** (Start Menu shortcut):
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\ManageStartMenuShortcut.ps1
   ```
   To remove the shortcut:
   ```powershell
   powershell -ExecutionPolicy Bypass -File scripts\ManageStartMenuShortcut.ps1 -Uninstall
   ```
3. Double-click the **snowflake icon** in the system tray (or right-click → **Settings...**) to configure Display, Accumulation, Physics, Performance, and General options.

### Mouse Controls
| Action | Effect |
| --- | --- |
| **Left-drag on snow** | Start and gradually roll a growing snowball |
| **Left-drag a snowball** | Roll horizontally to grow, lift/place gently on snow or stack into a snowman, or flick to throw |
| **Right-drag** (or **Shift + Left-drag**) a snowball | Aim backwards with trajectory preview and release to sling-throw |
| **Shovel Mode + Left-drag** | Delete snow down to `0 px` and clear snowballs/snowmen |
| **Left-drag a fireplace** | Reposition onto taskbar, window title bar, or across monitors |
| **Right-click** (or hover **`×`**) on a fireplace | Remove that individual fireplace |
| **Esc** | Cancel aiming throw or exit Shovel Mode |

### Command-Line Flags
- `--settings` — Open the Settings window immediately on startup.
- `--smoke-test <seconds>` — Run a timed multi-monitor diagnostic session logging detected monitors, surfaces, FPS, CPU %, and working-set RAM MB, then exit cleanly.

---

## Verification & Known Limitations

### Verified Results
- **Build:** Release build succeeds cleanly with **0 errors and 0 warnings** (standalone `DesktopSnow.exe` importing only standard Windows system DLLs + UCRT).
- **Unit Tests (`DesktopSnowCoreTests`):** **47 / 47 passed (100%)** in `0.59 s` covering multi-monitor negative-Y mapping, occlusion clipping, gradual rolling & volume conservation, deep snow nesting, infinite snowball radius & dynamic grid collisions, window border snow blocking, drag-shedding & minimized-window falling clumps, throwing & trajectory accuracy, object shattering & proportional falling snow, snowman stability/toppling/knockdown, shovel clearing, fireplace melting/evaporation, and JSON persistence.
- **Live Dual-Monitor Smoke Test** (`2560×1440` Landscape + `1080×1920` Portrait at `(2560, -476)`): Exit code **`0`**, **`0.31%`–`0.61%` total CPU**, **`49.7`–`50.7 MB` RAM**, **`58.9`–`59.1 FPS`** typical.

### Known Limitations
- **Smart App Control (Windows 11):** Unsigned locally compiled binaries may be blocked on machines with Smart App Control in Enforcement mode.
- **Elevated (UAC/Admin) Windows:** Per Windows UIPI, a non-elevated overlay cannot render above administrator windows.
- **Window-Drag Shedding:** Event-driven window updates are coalesced to 40 ms (~25 Hz) to minimize CPU usage, so rapid drags can show a slight 1–2 frame trail; if *"Show window contents while dragging"* is disabled in Windows, snow sheds upon release.
- **Fullscreen Applications:** Exclusive D3D fullscreen and maximized apps suppress the overlay on the affected monitor by design.
- **Single-Layer Z-Order:** Falling snow clumps render on one topmost overlay per monitor until landing on the next visible surface.
- **Cross-Monitor Window Dragging:** Snowballs and fireplaces transfer seamlessly across shared active monitor edges; dead-space borders bounce snowballs safely.

---

## License

Licensed under the [MIT License](LICENSE). Copyright (c) 2026 yatsumho1208-boop.
