param([string]$Zig = 'zig')
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build-zig | Out-Null
    $flags = @('c++','-target','x86-windows-gnu','-std=c++20','-O2','-fno-exceptions','-fno-rtti','-Wall','-Wextra','-s')
    & $Zig @flags proxy.cpp -shared -lbcrypt -luser32 -lole32 -lshell32 proxy.def -o build-zig/dinput8.dll
    if ($LASTEXITCODE) { throw 'DLL build failed' }
    & $Zig @flags tests/runtime.cpp -lshell32 -lbcrypt -luser32 -o build-zig/runtime_test.exe
    if ($LASTEXITCODE) { throw 'Runtime test build failed' }
    & $Zig @flags tests/smoke.cpp -o build-zig/Cryostasis.exe
    if ($LASTEXITCODE) { throw 'Test build failed' }
    & $Zig @flags tests/mouse.cpp -luser32 -o build-zig/mouse_test.exe
    if ($LASTEXITCODE) { throw "Mouse test build failed" }
    & .\build-zig\mouse_test.exe
    if ($LASTEXITCODE) { throw "Mouse test failed ($LASTEXITCODE)" }
    & $Zig @flags tests/audio.cpp -lbcrypt -lole32 -o build-zig/audio_test.exe
    if ($LASTEXITCODE) { throw 'Audio test build failed' }
    & .\build-zig\audio_test.exe
    if ($LASTEXITCODE) { throw "Audio test failed ($LASTEXITCODE)" }
    & $Zig @flags tests/laa.cpp -lbcrypt -luser32 -o build-zig/laa_test.exe
    if ($LASTEXITCODE) { throw 'LAA test build failed' }
    & .\build-zig\laa_test.exe
    if ($LASTEXITCODE) { throw "LAA test failed ($LASTEXITCODE)" }
    Copy-Item CryoFix.ini build-zig
    $existing = @(Get-ChildItem build-zig -Filter '*.dmp' -Name)
    & .\build-zig\Cryostasis.exe --dump
    if ($LASTEXITCODE) { throw 'DirectInput test failed' }
    $dump = Get-ChildItem build-zig -Filter '*.dmp' | Where-Object Name -NotIn $existing | Select-Object -First 1
    if (!$dump -or [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($dump.FullName),0,4) -ne 'MDMP') {
        throw 'Missing or invalid dump'
    }
} finally { Pop-Location }
