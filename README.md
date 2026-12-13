# CryoFix

A Windows patch for **Cryostasis: Sleep of Reason**. It adds widescreen and ultrawide support, raw mouse input, and the ability to switch headphones while playing.

> [!WARNING]
> **Work in progress (WIP).** Expect bugs and possible crashes. Back up your saves and settings before trying a prerelease.
>
> **AI disclosure.** This project was made with OpenAI Codex. AI helped write and review the code, run tests, and prepare this guide.

**v0.7.0** · **[Download the latest prerelease](https://github.com/fgsfds/CryoFix/releases/tag/prerelease)** · [Settings](#settings) · [Troubleshooting](#troubleshooting) · [Uninstall](#uninstall)

![The diary centered on a 32:9 display with snow filling both sides](docs/screenshots/menu-32x9-fixed.png)

## Install

CryoFix supports the verified **English Steam and GOG executables** on Windows. Keep the original game scripts and legacy PhysX runtime installed.

<details>
<summary>Upgrading from CryoFixDisplay.exe (0.5.4 or earlier)</summary>

Back up `config.cfg`, `CryoFix.ini`, and any modified scripts. If you used the old setup tool, run option **4** once to restore the original files. Check that the restore succeeded before removing the tool.

To keep your latest controls and audio settings, copy your backed-up `config.cfg` to `CryoFix.user.cfg` before launching. Leave the restored scripts in place.

</details>

1. Close the game and open its installation folder. In Steam, right-click **Cryostasis** and select **Manage → Browse local files**.
2. Extract `dinput8.dll` and `CryoFix.ini` from the ZIP into the folder containing `Cryostasis.exe`. If another mod uses `dinput8.dll`, back it up first.
3. Launch the original Steam build through Steam or start the GOG build normally. By default, CryoFix uses your desktop resolution in a borderless window.

You can keep `Cryostasis.exe`, `Cryostasis_laa.exe` and `Cryostasis_gog.exe` side by side. They share one INI and preferences file. CryoFix checks each executable by SHA-256 before enabling fixes.

**Updating from a recent version?** Replace only `dinput8.dll` to keep your settings.

> [!IMPORTANT]
> **The optional 4 GB patch changes the game executable.** CryoFix asks before applying it by default. Choose **No** to keep the original executable, or set `CheckLAAPatch=0` under `[Compatibility]` before the first launch.

<details>
<summary>What happens if I accept the 4 GB patch?</summary>

On 64-bit Windows, Large Address Aware (LAA) lets the game use up to 4 GiB of address space. This can help with crashes caused by low memory.

CryoFix backs up the original by appending `.bak` or a numbered suffix to its filename, removes the Steam wrapper if present, enables LAA, and restarts the game. Keep the backup for [uninstalling](#uninstall).

Declining turns off future prompts. Set `CheckLAAPatch=1` to ask again. The value `2` applies the patch without asking.

</details>

## What changes in the game?

| Original menu at 2560 × 1440 | With CryoFix |
|:---:|:---:|
| ![Stretched diary and lettering](docs/screenshots/menu-16x9-original.png) | ![Original diary proportions with extended snow](docs/screenshots/menu-16x9-fixed.png) |

- **Widescreen** — See more to the sides while keeping the same vertical view. The diary keeps its proportions, the heat gauge stays round, and movies fit the screen.
- **Input latency** — DirectX 9 uses part of the game’s existing pause to let the GPU catch up. DirectX 10 requests a one-frame render queue. Both work with raw mouse input on or off.
- **DirectX 10** — Shader Model 4 uses your desktop refresh rate instead of requesting 60 Hz. Apply VSync changes separately in **Options** to avoid restarting the renderer.
- **Game timing** — CryoFix reduces clock drift during long sessions and preserves sub-millisecond steps in slow motion. Higher frame rates no longer shorten the initial audio fade or rush the first player snapshot.
- **Frame rate** — A more precise timer prevents the game’s 1 ms pause from stretching to a full frame on some PCs. On DirectX 9 and 10, the upper-left counter shows frames per second, updated twice a second.
- **Alt+F4** — Closes the game while it has focus. Save first.
- **Mouse** — Raw movement works without added acceleration. The menu cursor follows Windows pointer speed independently of gameplay sensitivity.
- **Audio** — Connect headphones during play and choose them as the default Windows output. CryoFix follows the switch, even if you launched without a playback device.
- **Loading** — The preview has black margins. CryoFix helps keep the window responsive, though long loads can still pause.

## Settings

Edit [`CryoFix.ini`](CryoFix.ini) with the game closed. Changes take effect on the next launch.

| I want to… | Section | What to change |
|---|---|---|
| Use my desktop resolution | `[Display]` | Set `Resolution=0`. |
| Use a specific resolution | `[Display]` | Set `Resolution=3440x1440`, for example. |
| Use exclusive fullscreen | `[Display]` | Set `Borderless=0`. |
| Limit the frame rate | `[Display]` | Set `FPSLimit=120` for 120 FPS. Use 10–1000 or `0` for no cap. VSync can still limit FPS. Repeated loading-screen draws are exempt. |
| Hide the FPS counter | `[Display]` | Set `ShowFPS=0`. |
| See the startup logos | `[Display]` | Set `SkipLogos=0`. |
| Change the field of view | `[Widescreen]` | Adjust `BaseFOV` from 50 to 110. The default is 80 at 4:3. |
| Use the original audio or surround sound | `[Audio]` | Set `FollowDefaultDevice=0`. Automatic switching uses stereo. |
| Restore the original menu, HUD and movie layout | `[Widescreen]` | Set `FixUI=0`. |
| Restore DirectInput | `[Input]` | Set `RawMouseInput=0`. |

CryoFix automatically adjusts the camera and held items for wider screens. Older saves with a widened camera angle may still look too wide. CryoFix leaves stored angles intact.

CryoFix stores your in-game preferences in `CryoFix.user.cfg`. To reset them, close the game and move that file out of the game folder. CryoFix will start from the original `config.cfg` again.

## Troubleshooting

| Problem | What to try |
|---|---|
| Black screen on startup | Add `--safe-mode` to Steam’s Launch Options for an 800 × 600 window. Remove it after testing. |
| The menu still looks stretched | Check `CryoFix.log` for `Runtime overrides disabled`. Restore the original scripts and move `CryoFix.user.cfg` aside. |
| Crashes while loading or near water | Set `LowMemory=1` under `[Compatibility]`. This reduces texture quality and disables anti-aliasing, water reflections, and fluid effects. |
| Steam error `3:0000065432` | Restore the original executable or verify the game files in Steam. |
| Headphones stay silent | Check the default Windows output and keep the game's original `fmodex.dll`. |

<details>
<summary>Testing PhysX settings</summary>

Remove `--safe-mode` and set `LowMemory=0` first. Then change `PhysXMode` under `[Compatibility]` and restart.

| Value | Physics | Fluids |
|---|---|---|
| `0` | Use saved settings | Use saved settings |
| `1` | CPU | Use saved settings |
| `2` | CPU | Off |
| `3` | Request hardware acceleration | On |

Hardware acceleration depends on your drivers and PhysX runtime. Low-memory mode forces CPU physics with fluids off.

</details>

**Reporting a crash?** Include the level, steps to reproduce it, resolution, PhysX mode, and relevant lines from `CryoFix.log`. **Keep crash dumps private.** They may contain process memory. CryoFix uploads nothing.

<details>
<summary>Diagnostics</summary>

For an installation report, save [Check-CryoFix.ps1](Check-CryoFix.ps1) in the game folder and run `.\Check-CryoFix.ps1` there in PowerShell.

Under `[Diagnostics]`, use `EnableLogging=0` to stop logging or `EnableCrashDumps=0` to disable local dumps. When logging is enabled, CryoFix checks memory usage every 30 seconds.

</details>

## Uninstall

Close the game and remove CryoFix’s `dinput8.dll`. Restore any DLL you backed up. Keep `CryoFix.ini` and `CryoFix.user.cfg` if you plan to reinstall.

**If you applied the 4 GB patch**, removing the DLL leaves the executable patched. Restore the matching backup under its original filename or verify the game files in your store client.

## Building from source

<details>
<summary>Windows x86 build and tests</summary>

With Zig 0.14.1, run these commands from the repository root.

```powershell
.\build-zig.ps1 -Zig 'C:\path\to\zig.exe'
.\tests\fixture.ps1
```

For Visual Studio with the C++ desktop workload and Windows SDK, use CMake.

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix build/package
```

To test with game files, run `.\tests\display.ps1 -GameDir '<game-directory>'`. For CMake, add `-TestExe '.\build\Release\runtime_test.exe'`. These tests use isolated copies and require a desktop of at least 1280 × 720.

Package only `dinput8.dll` and `CryoFix.ini`. **Never install the test executable named `Cryostasis.exe`.**

</details>

## Acknowledgments

This guide was inspired by Wemino’s [EchoPatch](https://github.com/Wemino/EchoPatch), [MarkerPatch](https://github.com/Wemino/MarkerPatch), [MadnessPatch](https://github.com/Wemino/MadnessPatch), and [VorpalFix](https://github.com/Wemino/VorpalFix). Screenshots are from the Steam edition of *Cryostasis*.
