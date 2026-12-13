# CryoFix

A Windows patch for **Cryostasis: Sleep of Reason** that adds modern resolutions, corrects widescreen framing and gives the menu and gameplay separate mouse settings.

**v0.5.4** · [Installation](#how-to-install) · [Features](#features) · [Troubleshooting](#troubleshooting) · [Uninstall](#uninstall) · [Build](#building-from-source)

![CryoFix at 2560 × 720. The diary stays centered while snow fills the full 32:9 window.](docs/screenshots/menu-32x9-fixed.png)

## How to install

> [!NOTE]
> CryoFix targets the **English Steam release** (App ID 7850) on Windows. Keep the original 32-bit game executable and the legacy PhysX runtime installed. CryoFix leaves the executable and save files untouched.

1. Close the game. In Steam, right-click **Cryostasis** and choose **Manage → Browse local files**.
2. Extract the CryoFix package beside `Cryostasis.exe`. If upgrading, save a copy of your [CryoFix.ini](CryoFix.ini) first. Keep the existing `.CryoFix.bak` files.
3. Run **CryoFixDisplay.exe**. Enter **1** to apply the defaults and play through Steam, or **2** to apply without launching.
4. Launch through Steam as usual from then on. After upgrading, run option **2** again to regenerate the menu scripts.

> [!WARNING]
> If another mod already supplies `dinput8.dll`, keep its DLL and omit the CryoFix DLL. Display and widescreen settings still work. Raw input, menu latency control and crash diagnostics require the CryoFix DLL.

## Features

### Widescreen and ultrawide menus

| Original UI · 2560 × 1440 | CryoFix · 2560 × 1440 |
|:---:|:---:|
| ![FixUI off. The diary and lettering stretch horizontally across the window.](docs/screenshots/menu-16x9-original.png) | ![FixUI on. The diary retains its original proportions and snow fills the side margins.](docs/screenshots/menu-16x9-fixed.png) |

Both screenshots use the same resolution. Compare the width of the **Continue** lettering and the shape of the paper clip above the logo.

- **`FixUI=1`** keeps the diary at its original 4:3 proportions. The logo sits partly behind the dark panel, and the clickable areas follow the repositioned controls.
- Narrow strips of the snowy background repeat in alternating directions under the falling snow. Some repetition remains visible at 32:9.
- CryoFix also adjusts selected HUD elements, interaction graphics and event text. Set `FixUI=0` to use the original UI scaling.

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
- Sizes below 800 × 600, larger than the desktop or unavailable in exclusive mode fall back to the desktop size. Shader Model 4 may ignore windowed mode.

Run option **2** after switching monitors or changing in-game video settings. CryoFix sets the resolution and aspect ratio together.

### Field of view and cutscenes

The camera and the first-person model have separate fields of view. To see more of the world, adjust `BaseFOV`. To change how the hands and held items are framed, use `ScaleViewmodel`.

| Setting in `[Widescreen]` | Default | Effect |
|---|---|---|
| `BaseFOV` | `80` | Horizontal camera angle at 4:3, in whole degrees from 50 to 110. |
| `HorPlus` | `1` | Keeps the vertical view steady and expands the horizontal view on wider screens. Use `0` for a fixed horizontal angle. |
| `ScaleViewmodel` | `1` | Applies widescreen correction to each first-person model and the 3D gauge using its own original angle. Use `0` to keep those original angles. |
| `FitMovies` | `1` | Fits scripted 16:9 movies inside the screen and prevents negative letterbox bars. |

With `BaseFOV=80` and `HorPlus=1`, the calculated horizontal view is **96.42° at 16:9** and **112.33° at 2560 × 1080**. Scripted cameras, zoom and settings stored in saves can differ.

### Raw mouse input

**`RawMouseInput=1`** uses relative mouse movement without adding acceleration, smoothing or frame-time scaling. In-game sensitivity and scripted camera limits still apply. Buttons, scrolling and the keyboard continue through DirectInput.

The following settings affect the **menu only**. They require raw input.

| Setting in `[Input]` | Default | Effect |
|---|---|---|
| `UseSystemMenuSensitivity` | `1` | Follows the Windows pointer speed slider without applying Enhance pointer precision. Set to `0` for one pixel per count at 100% speed. |
| `MenuMouseSpeed` | `100` | Percentage of the selected speed. Try `75` for a slower cursor or `125` for a faster one. Accepts 1–400. Use `0` for the game's original scaling. |
| `LowLatencyMenu` | `1` | In focused Direct3D 9 menus, briefly waits for earlier GPU work before sampling movement. Keeps the game-drawn cursor and your VSync setting. |

The latency option uses a high-resolution timer and a 5 ms polling budget. It falls back after eight consecutive timeouts or a query failure. If the menu stutters, try `LowLatencyMenu=0`. Input timing was tested at 120 Hz. End-to-end display latency has not been measured.

### Applying your settings

| Changed in `CryoFix.ini` | What to do |
|---|---|
| `[Display]`, `[Widescreen]`, `[Compatibility]` | Close the game and run **CryoFixDisplay.exe → 2**. |
| `[Input]`, `[Diagnostics]` | Restart the game through Steam. |

## Troubleshooting

### The game starts with a black screen

Run **CryoFixDisplay.exe → 3** for an 800 × 600 window with startup logos disabled. Launch through Steam. Use option **2** to reapply your preferred settings.

### The game crashes while loading or creating fluid effects

The stock game has about **2 GiB of virtual address space**. Option **5** applies a persistent low-memory profile. It lowers diffuse, normal and specular texture quality, turns off anti-aliasing and water reflections, requests CPU physics and disables fluids. This can reduce memory demand. It does not repair engine leaks.

To test physics separately, change `PhysXMode` under `[Compatibility]` and apply with option **2**.

| Value | Physics | Fluids |
|---|---|---|
| `0` (default) | Keep current setting | Keep current setting |
| `1` | Request CPU | Keep current setting |
| `2` | Request CPU | Disable |
| `3` | Request hardware acceleration | Enable |

Hardware acceleration depends on runtime and driver support. Disabling fluids removes some effects. These profiles leave cloth and shader model settings unchanged. Returning to `0` preserves the current values, including any earlier profile. See [Uninstall](#uninstall) for the full restore procedure.

> [!CAUTION]
> The tested Large Address Aware modification caused Steam application load error `3:0000065432` before CryoFix initialized. Restore the stock Steam executable if you encounter this error.

### Setup rejects a file

The utility verifies the executable and twelve original scripts. It checks generated scripts for manual edits before replacing them. Keep other script mods separate and preserve any edits before restoring files. Run `CryoFixDisplay.exe --preview` to check the proposed settings without writing them.

### Checking the log and reporting a crash

Run `.\Check-CryoFix.ps1` in PowerShell from the game directory to check expected DLL locations, executable flags and display settings. File presence alone cannot establish PhysX compatibility.

| Setting in `[Diagnostics]` | Default | Output |
|---|---|---|
| `EnableLogging` | `1` | Appends build, display, input and memory information to `CryoFix.log`. |
| `MemoryInterval` | `30` | Seconds between virtual address space samples, from 5 to 3600. Use `0` to stop periodic samples. |
| `EnableCrashDumps` | `1` | Attempts to save a local `CryoFix-*.dmp` on an unhandled exception. |

After moving the mouse, look for `Raw relative mouse counts delivered` in the log. The memory figures describe the process address space and largest free region, not video memory. Early startup failures can occur before logging begins.

When reporting a crash, include the level, steps to reproduce, resolution, PhysX mode and the relevant log lines. **Keep dumps private.** They can contain process memory. CryoFix uploads nothing.

## Uninstall

> [!WARNING]
> Option **4** restores the first backups of the scripts, `config.cfg` and `Data\Scripts\init.cfg`. This discards later changes to controls, audio and video settings. Save a copy of your current settings first.

1. Close the game and run **CryoFixDisplay.exe → 4**. Keep the adjacent `.CryoFix.bak` files together until restoration succeeds.
2. To keep CryoFix with normal settings, review your INI and run option **2**. To uninstall, remove only the CryoFix files you installed.

## Building from source

<details>
<summary>Windows x86 build, tests and command-line options</summary>

With Zig 0.14.1, run `.\build-zig.ps1 -Zig 'C:\path\to\zig.exe'`. The script builds in `build-zig` and tests mouse handling, DirectInput creation and synthetic crash reporting.

For Visual Studio with the C++ desktop workload and Windows SDK, run the following from the repository root.

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix build/package
```

Run `.\tests\display.ps1 -GameDir '<game-directory>'` with the game closed. The display tests use temporary copies and expect a desktop of at least 1280 × 720.

**Never install the test executable named `Cryostasis.exe`.** The runtime files are `CryoFixDisplay.exe`, `dinput8.dll` and `CryoFix.ini`. Include `Check-CryoFix.ps1`, this README and `docs/screenshots` for the illustrated guide.

| Command-line switch | Equivalent action |
|---|---|
| `--preview` | Read-only configuration check |
| `--apply` | Option 2 |
| `--safe` | Option 3 |
| `--restore` | Option 4 |
| `--low-memory` | Option 5 |

None of these switches launches the game.

</details>

## Acknowledgments

The presentation of this guide takes inspiration from Wemino's [EchoPatch](https://github.com/Wemino/EchoPatch), [MarkerPatch](https://github.com/Wemino/MarkerPatch), [MadnessPatch](https://github.com/Wemino/MadnessPatch) and [VorpalFix](https://github.com/Wemino/VorpalFix). Screenshots were captured in the Steam edition of *Cryostasis*.
