# CryoFix 0.5.4

Windows x86 display and startup tools for Cryostasis on Steam (app 7850). The display utility prepares settings before Steam starts the game. The optional DirectInput proxy supplies raw mouse movement, logs the resulting game window and collects crash diagnostics.

## Quick start

1. Close Cryostasis. Extract the release beside the installed Cryostasis.exe. Keep any third-party dinput8.dll in place and omit the CryoFix DLL if there is a conflict. Save any previous CryoFix.ini before upgrading.
2. Run **CryoFixDisplay.exe** and enter **1** to apply the defaults and [start through Steam](steam://rungameid/7850). Option 2 applies settings without launching. The tool checks the executable SHA-256 before making edits.
3. On subsequent launches, use Steam normally. Run the utility again after changing displays, editing the INI or changing video options in game. The video menu displays the configured aspect ratio. Use CryoFixDisplay to change the ratio and resolution together.

## Raw mouse input

RawMouseInput=1 under [Input] is the default. The DLL reads relative WM_INPUT counts from the DirectInput thread and passes their sum to the game once per mouse poll. CryoFix adds no acceleration, smoothing or frame-time scaling. It preserves the wheel, buttons, keyboard and Windows pointer settings. Game sensitivity and scripted camera limits still apply.

UseSystemMenuSensitivity=1 under [Input] follows the Windows pointer speed slider in menus only. CryoFix reads the speed at most once per second during movement and applies the linear multiplier without Enhance pointer precision. It leaves Windows settings untouched. Set UseSystemMenuSensitivity=0 to return to one pixel per count. MenuMouseSpeed scales either mode by a percentage from 1 to 400, with 100 as the default. Set it to 0 for the original game scaling. This requires RawMouseInput=1. CryoFix updates the live script coordinates used for drawing and hit testing. The cursor is still drawn by the game, so frame latency can remain. Restart after changes.

LowLatencyMenu=1 under [Input] enables a short GPU wait before polling the mouse in visible, focused Direct3D 9 menus. This lets movement arriving during the wait affect the upcoming frame. It requires RawMouseInput=1 and a high-resolution waitable timer. It leaves VSync, gameplay sensitivity and the software cursor unchanged. The polling loop targets a 5 ms budget and falls back after eight consecutive timeouts or a query failure. If menu performance drops, set LowLatencyMenu=0 and restart. The log reports when D3D9 pacing activates.

With logging enabled, move the mouse while the game has focus and look for **Raw relative mouse counts delivered** in CryoFix.log. Until relative movement arrives, or when raw input is unavailable, the DLL passes through DirectInput. Set RawMouseInput=0 and restart to disable the wrapper. No display setup is needed for input changes.

## Memory and PhysX compatibility

The supported Steam executable has about 2 GiB of virtual address space. Enabling Large Address Aware on this exact build caused Steam application load error 3:0000065432 before DirectInput initialized. Restoring the stock executable fixed startup. CryoFix detects this modified build and leaves the executable untouched.

Option 5 (--low-memory) applies the display and widescreen settings plus low diffuse, normal and specular texture quality, disables anti-aliasing and water reflections, requests CPU physics and disables fluids. Use it to troubleshoot texture allocation or fluid failures. It trades visual detail for lower resource demands and does not repair leaks. These changes persist. Option 4 restores the original settings, after which you can reapply the normal profile.

Set PhysXMode under [Compatibility] in CryoFix.ini, then apply with option 1 or 2. These are game configuration workarounds. The legacy PhysX runtime must still be installed.

| Mode | Behavior |
|---|---|
| 0 | Preserve current values. This is the default and does not undo an earlier profile. |
| 1 | Request CPU physics and leave the current fluid setting alone. |
| 2 | Request CPU physics and disable fluids. Try this for fluid creation failures. Some effects will be absent. |
| 3 | Request hardware physics and enable fluids. Actual acceleration depends on runtime and driver support. |

All profiles leave cloth and shader model alone. In-game options can change the values. Mode 2 has not been validated through the affected chapters.

## Display options

| CryoFix.ini key | Default | Behavior |
|---|---|---|
| Width, Height | 0, 0 | Use the current primary desktop size. Set both for a custom size. |
| Borderless | 1 | Use the game's borderless window at the desktop refresh rate. A smaller size opens at the top left. Set 0 for exclusive fullscreen. |
| SkipLogos | 1 | Skip startup logos. Set 0 to show them. |

The tool writes width, height and the computed ratio to `config.cfg`, plus window and logo flags to `Data\Scripts\init.cfg`. Invalid sizes, sizes below 800x600 or larger than the desktop, and exclusive modes absent from Windows' list fall back to the desktop size. No system refresh rate change is requested. Shader Model 4 may ignore windowed mode. The tool preserves shader and physics settings. High-frame-rate gameplay behavior is unchanged.

## Widescreen options

These settings use the [Widescreen] section of CryoFix.ini. Run CryoFixDisplay again after changes.

| Key | Default | Behavior |
|---|---|---|
| BaseFOV | 80 | Horizontal camera angle at 4:3 in whole degrees from 50 to 110. |
| HorPlus | 1 | Preserve vertical framing above 4:3. Set 0 for a fixed horizontal angle. |
| ScaleViewmodel | 1 | Adapt each first-person model and 3D gauge from its authored angle. |
| FixUI | 1 | Center the 4:3 notebook, extend its snowy margins across wide screens, adjust labels, event messages, interaction art and pointer coordinates. Set 0 to use stock UI coordinates. |
| FitMovies | 1 | Fit scripted 16:9 video rectangles and skip negative letterbox bars on wide screens. |

The main menu keeps the original logo partly behind the dark panel. CryoFix mirrors narrow strips of the installed background along both sides, under the animated snow. No replacement textures are needed. Run option 2 after upgrading to regenerate the menu scripts.

For an 80-degree baseline, the tool computes 96.42 degrees at 16:9 and 112.33 at 64:27. It updates the default camera and scripted resets after movies and in two late levels. Authored cutscene cameras, zoom effects and values embedded in existing saves may differ.

This is a preview for the matching English Steam installation. Alongside the two configuration files, the utility checks twelve original scripts by SHA-256 and generates edits locally. They cover the menu, GUI, first-person model definitions, movie transitions, BIOS90 and BIOS91. Unrecognized scripts and hand-edited generated files stop the operation before replacement. Keep other script mods separate. A failed replacement triggers rollback. If rollback itself fails, use the adjacent backups.

The main menu was visually checked in ultrawide windows. The camera and movie calculations were checked on file copies. Gameplay framing, every menu hit target, HUD elements and individual cinematics still need playtesting.

## Recovery and removal

- Option 3 requests 800x600 windowed with logos off. Then launch from Steam.
- Option 4 restores the original scripts and both configuration files. **This discards later settings changes, including controls and audio.** Save newer files first if needed. The originals are retained beside their respective files with the suffix `.CryoFix.bak`. Keep the backups together. To reset the baseline, move all backups elsewhere before applying again.
- To uninstall, restore with option 4, then remove the CryoFix files you installed. Saves are never patched.
- Command-line options are `--preview` (read only), `--apply`, `--safe` and `--restore`. These commands do not launch the game. Run `./Check-CryoFix.ps1` in PowerShell from the game folder for dependency checks.

## Diagnostics

In the INI, set EnableLogging or EnableCrashDumps to 0 to disable that feature. Both default to 1. Restart after changes. Unknown executable hashes receive diagnostics only.

The proxy reports free and total process virtual address space and the largest free region at startup. MemoryInterval sets the sampling period in seconds from 5 through 3600. Zero disables periodic samples. This measures virtual memory, not GPU memory. Logs stay in the game directory and append between runs. Remove old logs when the game is closed if necessary.

The checker tests file presence in the game, Windows x86 system and local PATH directories. It does not load libraries or validate PhysX compatibility. It also reports the Large Address Aware flag and warns about mismatched display settings.

The DLL initializes on the first DirectInput call. Earlier startup failures can leave no log. Logs and dumps require write access and are never uploaded. Treat dumps as private because they can include process memory. The exception filter writes a best-effort normal minidump and chains to the previous filter. Handled errors, process termination, hangs and later filter replacements can prevent capture.

## Build and test

Use Zig 0.14.1 on Windows with `./build-zig.ps1 -Zig 'C:\path\to\zig.exe'`. The script builds in build-zig and checks mouse counts, DirectInput creation and a synthetic exception through the installed filter. The test executable is named Cryostasis.exe to exercise host detection. **Never copy the test executable into the game directory.**

Alternative Visual Studio build with the C++ desktop workload and Windows SDK

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix build/package
```

Run `./tests/display.ps1 -GameDir <game-directory>` with the game closed to test file edits on temporary copies. The custom mode test expects a desktop of at least 1280x720.

Distribute only CryoFixDisplay.exe, the DLL, INI, checker and README. No game assets are required to build.
