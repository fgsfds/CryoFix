# CryoFix 0.1.0

A Windows x86 diagnostics preview for Cryostasis (Steam app 7850). This version identifies the executable, forwards DirectInput, logs startup and can collect local crash dumps. It leaves graphics, physics, saves and executable flags alone.

## Install and remove

1. Close the game. Run `./Check-CryoFix.ps1 -GameDir 'D:\Games\[Steam]\steamapps\common\Cryostasis'` from PowerShell to inspect the game before installing. Adjust the path for your library.
2. Copy only `dinput8.dll` and `CryoFix.ini` beside the installed Cryostasis.exe. Stop if either file already exists. The proxy supports the game's DirectInput8Create import only.
3. Launch through Steam using [Play Cryostasis](steam://rungameid/7850). Look for `CryoFix.log` in the game directory. A return code of 0x00000000 means DirectInput succeeded.
4. To uninstall, close the game and remove the two files you copied. Logs and dumps may be deleted separately.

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

Distribute only the DLL, INI, checker and README. No game assets are required to build.
