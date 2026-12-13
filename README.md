# CryoFix

A Windows patch for **Cryostasis: Sleep of Reason** that adds modern resolutions, corrects widescreen framing and gives the menu and gameplay separate mouse settings.

**v0.6.9** · [Installation](#how-to-install) · [Features](#features) · [Troubleshooting](#troubleshooting) · [Uninstall](#uninstall) · [Build](#building-from-source)

![CryoFix at 2560 × 720. The diary stays centered while snow fills the full 32:9 window.](docs/screenshots/menu-32x9-fixed.png)

[Download the latest Windows prerelease](https://github.com/fgsfds/CryoFix/releases/tag/prerelease)

Each successful build of the current `main` commit updates this prerelease. The ZIP contains only `dinput8.dll` and the default `CryoFix.ini`. Back up your custom INI before extracting it.

## How to install

> [!NOTE]
> CryoFix targets the **English Steam release** (App ID 7850) on Windows. Keep the original 32-bit game executable and the legacy PhysX runtime installed. The optional Large Address Aware (LAA) patch replaces the executable and backs up the original. Set `CheckLAAPatch=0` under `[Compatibility]` to keep the executable untouched.

1. Close the game. In Steam, right-click **Cryostasis** and choose **Manage → Browse local files**.
2. Copy **`dinput8.dll`** and **[`CryoFix.ini`](CryoFix.ini)** beside `Cryostasis.exe`. The INI is optional if you want the defaults.
3. Start the game through Steam. CryoFix reads the INI at startup and supplies the game with in-memory versions of its settings and scripts. To change a setting, edit the INI and restart.

> [!WARNING]
> If another mod already supplies `dinput8.dll`, back it up first. Only one DLL with that name can occupy this location. CryoFix requires the original supported scripts.

<details>
<summary>Upgrading from 0.5.4 or earlier</summary>

Before replacing the old files, back up your current `config.cfg`, `CryoFix.ini` and any modified scripts. **Only if you used the previous setup tool**, use option **4** of your old `CryoFixDisplay.exe` once to restore the original files. This restores earlier control and audio settings too. Keep the old backups. If restoration fails, resolve the missing or modified originals before continuing.

Move the old utility out of the game directory and install the DLL and INI above. To keep your most recent controls and audio, copy the backed-up game configuration to `CryoFix.user.cfg` before launching. Do not copy generated scripts back.

</details>

## Features

### Widescreen and ultrawide menus

| Original UI · 2560 × 1440 | CryoFix · 2560 × 1440 |
|:---:|:---:|
| ![FixUI off. The diary and lettering stretch horizontally across the window.](docs/screenshots/menu-16x9-original.png) | ![FixUI on. The diary retains its original proportions and snow fills the side margins.](docs/screenshots/menu-16x9-fixed.png) |

Both screenshots use the same resolution. Compare the width of the **Continue** lettering and the shape of the paper clip above the logo.

- **`FixUI=1`** keeps the diary at its original 4:3 proportions. The logo sits partly behind the dark panel, and the clickable areas follow the repositioned controls.
- CryoFix builds the main menu background as one texture in memory. It preserves the original diary and blends the ice at each edge into a separate, non-repeating snow pattern. The game’s animated snowfall covers the full screen. If the original background has been modified, CryoFix stretches one margin per side.
- On widescreen displays, `FixUI=1` keeps the heat gauge round and anchors the 3D HUD to the screen edges. It also adjusts interaction graphics and event text. Set `FixUI=0` to use the original UI scaling.

### Resolution and borderless mode

Leave `Width` and `Height` at **0** to use your primary desktop resolution. For a custom size, edit both values in `CryoFix.ini`. For example, a 3440 × 1440 monitor can use the following settings.

```ini
[Display]
Width=3440
Height=1440
Borderless=1
SkipLogos=1
```

- **`Borderless=1`** uses a borderless window at the desktop refresh rate. A smaller window opens at the top left. Set it to `0` for exclusive fullscreen.
- **`SkipLogos=1`** skips the startup logos. Set it to `0` to play them.
- Sizes below 800 × 600, larger than the desktop or unavailable in exclusive mode fall back to the desktop size.

### Shader Model 4 (DirectX 10)

CryoFix removes the original 60 Hz request. Borderless mode follows the desktop refresh rate. Exclusive mode requests the desktop rate at the selected resolution. Actual frame rates depend on the hardware, scene and driver settings.

You can turn VSync on or off in **Options**. Apply it separately to avoid restarting the DirectX 10 renderer. Applying other video settings at the same time still triggers the game's renderer restart.

The diary and generated ice use the same shader with the original Steam menu materials. With logging enabled, `CryoFix.log` reports the VSync state and a short sample of frame presentations per second.

CryoFix computes the aspect ratio at startup. Keep both dimensions at zero to follow the desktop when switching monitors. Use `SafeMode=1` under `[Display]` for an 800 × 600 window with startup logos skipped and original widescreen scripts.

### Field of view and cutscenes

The camera and the first-person model have separate fields of view. To see more of the world, adjust `BaseFOV`. To change how the hands and held items are framed, use `ScaleViewmodel`.

| Setting in `[Widescreen]` | Default | Effect |
|---|---|---|
| `BaseFOV` | `80` | Horizontal camera angle at 4:3, in whole degrees from 50 to 110. |
| `HorPlus` | `1` | Keeps the vertical view steady and expands the horizontal view on wider screens. Use `0` for a fixed horizontal angle. |
| `ScaleViewmodel` | `1` | Widens the field of view for hands and held items. Use `0` to keep their original angles. The 3D HUD uses its original angles with `FixUI=1`. |
| `FitMovies` | `1` | Fits scripted 16:9 movies inside the screen and prevents negative letterbox bars. |

With `BaseFOV=80` and `HorPlus=1`, the calculated horizontal view is **96.42° at 16:9** and **112.33° at 2560 × 1080**. CryoFix applies the adjustment when the renderer builds the world projection. Zoom and in-engine camera transitions keep their original timing. `BaseFOV` changes the normal view and scales the other angles proportionally in projection space.

The game keeps its original camera values in new saves. An older save that already contains a widened angle can still look too wide because the game stores no indication of which patch produced it. CryoFix leaves these values intact. The Chronos camera returns to its normal 80° input if the exit script interrupts the transition.

### Loading screens

The save preview stays centered with black margins. During loading, CryoFix checks for Windows messages as Direct3D 9 or 10 presents frames. This helps keep the window responsive. A long operation that stops presenting frames can still cause a temporary pause.

### Raw mouse input

**`RawMouseInput=1`** uses relative mouse movement without adding acceleration, smoothing or frame-time scaling. In-game sensitivity and scripted camera limits still apply. Buttons, scrolling and the keyboard continue through DirectInput.

The following settings affect the **menu only**. They require raw input.

| Setting in `[Input]` | Default | Effect |
|---|---|---|
| `UseSystemMenuSensitivity` | `1` | Follows the Windows pointer speed slider without applying Enhance pointer precision. Set to `0` for one pixel per count at 100% speed. |
| `MenuMouseSpeed` | `100` | Percentage of the selected speed. Try `75` for a slower cursor or `125` for a faster one. Accepts 1–400. Use `0` for the game's original scaling. |
| `LowLatencyMenu` | `1` | In focused Direct3D 9 menus, briefly waits for earlier GPU work before sampling movement. Keeps the game-drawn cursor and your VSync setting. |

The latency option uses a high-resolution timer and a 5 ms polling budget. It falls back after eight consecutive timeouts or a query failure. If the menu stutters, try `LowLatencyMenu=0`. Input timing was tested at 120 Hz. End-to-end display latency has not been measured.

### Switching headphones while playing

**`FollowDefaultDevice=1`** under `[Audio]` keeps the game mixing even if you launch without a playback device. Connect your headphones and select them as the default output in Windows. CryoFix checks the default twice a second and discards audio while disconnected, so playback resumes at the current point. Bluetooth pairing can take longer.

This uses the original FMOD event system with a buffered stereo output through Windows shared mode. It can add latency. For the original output or surround sound, set `FollowDefaultDevice=0` and restart. The switch requires the bundled Steam version of `fmodex.dll`.

### Where settings live

- **`CryoFix.ini`** controls every feature. Changes take effect on the next Steam launch.
- **`CryoFix.user.cfg`** stores your in-game preferences separately. On the first run, CryoFix starts from `config.cfg`. It redirects the game's settings writes and keeps forced resolution, physics and low-memory values out of the saved profile. Move the profile aside with the game closed to reset it.
- **`CryoFix.log`** reports the requested resolution, FOV, UI scale and PhysX mode, followed by the files served at runtime and the actual game window. Original settings and scripts stay on disk unchanged.

## Troubleshooting

### The game starts with a black screen

Set `SafeMode=1` under `[Display]` and start through Steam. Set it back to `0` after testing. Safe mode takes priority over the low-memory and PhysX overrides.

### The game crashes while loading or creating fluid effects

The stock game has about **2 GiB of virtual address space**. Set `LowMemory=1` under `[Compatibility]` to try the low-memory profile. It lowers diffuse, normal and specular texture quality, turns off anti-aliasing and water reflections, requests CPU physics and disables fluids. This can reduce memory demand. It does not repair engine leaks.

To test physics separately, change `PhysXMode` under `[Compatibility]` with `LowMemory=0` and restart.

| Value | Physics | Fluids |
|---|---|---|
| `0` (default) | Keep current setting | Keep current setting |
| `1` | Request CPU | Keep current setting |
| `2` | Request CPU | Disable |
| `3` | Request hardware acceleration | Enable |

Hardware acceleration depends on runtime and driver support. Disabling fluids removes some effects. These profiles leave cloth and shader model settings unchanged. Set both `LowMemory` and `PhysXMode` to `0` and restart to use your saved preferences.

> [!NOTE]
> On 64-bit Windows, LAA allows the 32-bit process to use up to 4 GiB of virtual address space. It cannot prevent every crash. Check `CryoFix.log` for the actual address space after restarting.

Under `[Compatibility]`, `CheckLAAPatch=1` prompts once on a supported unpatched build. Declining saves `0` (disabled). Use `2` only for unattended patching. The patch removes the Steam wrapper where present, enables LAA and restarts the game. Both input and output must match known SHA-256 hashes. CryoFix preserves the original as `Cryostasis.exe.bak` or the first free numbered backup. An existing `.new` file blocks installation.

The check runs when DirectInput starts. If Windows or Steam stops the game before that point, including error `3:0000065432`, restore the stock executable or verify the game files in Steam. CryoFix does not change system security settings.

### The menu still looks stretched

Check `CryoFix.log` for **Runtime overrides disabled**. CryoFix checks the executable and twelve original scripts, including the game's preference writer. A mismatched script, invalid profile or unsupported setting can prevent the overrides from activating. Restore original scripts and try moving `CryoFix.user.cfg` aside. If validation fails on a recognized installation, settings writes go to `CryoFix.fallback.cfg` to protect the original config and your existing profile.

### Checking the log and reporting a crash

Run `.\Check-CryoFix.ps1` in PowerShell from the game directory to check expected DLL locations, executable flags, requested overrides and the most recent logged window. File presence alone cannot establish PhysX compatibility.

| Setting in `[Diagnostics]` | Default | Output |
|---|---|---|
| `EnableLogging` | `1` | Appends build, display, input and memory information to `CryoFix.log`. |
| `MemoryInterval` | `30` | Seconds between virtual address space samples, from 5 to 3600. Use `0` to stop periodic samples. |
| `EnableCrashDumps` | `1` | Attempts to save a local `CryoFix-*.dmp` on an unhandled exception. |

After moving the mouse, look for `Raw relative mouse counts delivered` in the log. The memory figures describe the process address space and largest free region, not video memory. Early startup failures can occur before logging begins.

When reporting a crash, include the level, steps to reproduce, resolution, PhysX mode and the relevant log lines. **Keep dumps private.** They can contain process memory. CryoFix uploads nothing.

## Uninstall

Close the game and move the CryoFix `dinput8.dll` out of the game directory. The next Steam launch uses the original settings and scripts. Keep `CryoFix.user.cfg` if you plan to reinstall. You can remove the INI, guide, checker, logs and other CryoFix files separately. If you used LAA, removing the DLL leaves the executable patched. With the game closed, keep a copy of the patched file and restore the corresponding backup as `Cryostasis.exe`, or verify the game files in Steam.

## Building from source

<details>
<summary>Windows x86 build and tests</summary>

With Zig 0.14.1, run `.\build-zig.ps1 -Zig 'C:\path\to\zig.exe'`. The script builds in `build-zig` and tests mouse handling, audio, LAA, DirectInput creation and synthetic crash reporting. Run `.\tests\fixture.ps1` afterward to test virtual file reads without an installed game.

For Visual Studio with the C++ desktop workload and Windows SDK, run the following from the repository root.

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix build/package
```

Run `.\tests\display.ps1 -GameDir '<game-directory>'` after the Zig build to check the runtime readers and settings on isolated copies. For CMake, also pass `-TestExe '.\build\Release\runtime_test.exe'`. The tests expect a desktop of at least 1280 × 720.

**Never install the test executable named `Cryostasis.exe`.** Package `dinput8.dll` and `CryoFix.ini`. Include `Check-CryoFix.ps1`, this README and `docs/screenshots` for the illustrated guide.

</details>

## Acknowledgments

The presentation of this guide takes inspiration from Wemino's [EchoPatch](https://github.com/Wemino/EchoPatch), [MarkerPatch](https://github.com/Wemino/MarkerPatch), [MadnessPatch](https://github.com/Wemino/MadnessPatch) and [VorpalFix](https://github.com/Wemino/VorpalFix). Screenshots were captured in the Steam edition of *Cryostasis*.
