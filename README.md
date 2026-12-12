# CryoFix 0.2.0

Windows x86 display and startup tools for Cryostasis on Steam (app 7850). The display utility prepares settings before Steam starts the game. The optional DirectInput proxy logs the resulting game window and collects crash diagnostics.

## Quick start

1. Close Cryostasis. Extract the release beside the installed Cryostasis.exe. Keep any third-party dinput8.dll in place and omit the CryoFix DLL if there is a conflict. Save any previous CryoFix.ini before upgrading.
2. Run **CryoFixDisplay.exe** and enter **1** to apply the defaults and [start through Steam](steam://rungameid/7850). Option 2 applies settings without launching. The tool checks the executable SHA-256 before making edits.
3. On subsequent launches, use Steam normally. Run the utility again after changing displays, editing the INI or changing video options in game. The original menu can overwrite custom aspect ratios.

## Display options

| CryoFix.ini key | Default | Behavior |
|---|---|---|
| Width, Height | 0, 0 | Use the current primary desktop size. Set both for a custom size. |
| Borderless | 1 | Use the game's borderless window at the desktop refresh rate. A smaller size opens at the top left. Set 0 for exclusive fullscreen. |
| SkipLogos | 1 | Skip startup logos. Set 0 to show them. |

The tool writes width, height and the computed ratio to `config.cfg`, plus window and logo flags to `Data\Scripts\init.cfg`. Invalid sizes, sizes below 800x600 or larger than the desktop, and exclusive modes absent from Windows' list fall back to the desktop size. No system refresh rate change is requested. Shader Model 4 may ignore windowed mode. The tool preserves shader and physics settings. Camera FOV, HUD scaling and high-frame-rate gameplay fixes are outside this release.

## Recovery and removal

- Option 3 requests 800x600 windowed with logos off. Then launch from Steam.
- Option 4 replaces both configuration files with their first pre-apply copies. **This discards later settings changes, including controls and audio.** Save newer files first if needed. The two originals are retained beside their respective files with the suffix `.CryoFix.bak`. Keep the backups together. To reset the baseline, move both backups elsewhere before applying again.
- To uninstall, restore first if desired, then remove the CryoFix files you installed. The game executable and saves are never patched.
- Command-line options are `--preview` (read only), `--apply`, `--safe` and `--restore`. These commands do not launch the game. Run `./Check-CryoFix.ps1` in PowerShell from the game folder for dependency checks.

## Diagnostics

In the INI, set EnableLogging or EnableCrashDumps to 0 to disable that feature. Both default to 1. Restart after changes. Unknown executable hashes receive diagnostics only.

The checker tests file presence in the game, Windows x86 system and local PATH directories. It does not load libraries or validate PhysX compatibility. It also reports the Large Address Aware flag and warns about mismatched display settings.

The DLL initializes on the first DirectInput call. Earlier startup failures can leave no log. Logs and dumps require write access and are never uploaded. Treat dumps as private because they can include process memory. The exception filter writes a best-effort normal minidump and chains to the previous filter. Handled errors, process termination, hangs and later filter replacements can prevent capture.

## Build and test

Use Zig 0.14.1 on Windows with `./build-zig.ps1 -Zig 'C:\path\to\zig.exe'`. The script builds in build-zig and checks DirectInput creation and a synthetic exception through the installed filter. The test executable is named Cryostasis.exe to exercise host detection. **Never copy the test executable into the game directory.**

Alternative Visual Studio build with the C++ desktop workload and Windows SDK

```powershell
cmake -S . -B build -A Win32
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix build/package
```

Run `./tests/display.ps1 -GameDir <game-directory>` with the game closed to test file edits on temporary copies. The custom mode test expects a desktop of at least 1280x720.

Distribute only CryoFixDisplay.exe, the DLL, INI, checker and README. No game assets are required to build.
