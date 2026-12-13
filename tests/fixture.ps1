param([string]$TestExe = "$PSScriptRoot\..\build-zig\runtime_test.exe")
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $TestExe).Path
$dir = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))
Push-Location -LiteralPath $dir.FullName
try {
    $lines = @('@v.sx = 800', '@v.sy = 600', '@audio_volume = 80') + @('// padding' * 100)
    $lines | Set-Content -LiteralPath fixture.cfg -Encoding ascii
    $hash = (Get-FileHash fixture.cfg).Hash
    & $exe --fixture
    if ($LASTEXITCODE) { throw "Virtual file test failed ($LASTEXITCODE)" }
    if ((Get-FileHash fixture.cfg).Hash -ne $hash) { throw 'Fixture changed on disk' }
} finally {
    Pop-Location
    Remove-Item -LiteralPath (Join-Path $dir.FullName 'fixture.cfg') -ErrorAction SilentlyContinue
    [IO.Directory]::Delete($dir.FullName)
}
