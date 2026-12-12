param(
    [Parameter(Mandatory)][string]$GameDir,
    [string]$Setup = "$PSScriptRoot\..\build-zig\CryoFixDisplay.exe"
)
$ErrorActionPreference = 'Stop'
$root = Join-Path ([IO.Path]::GetTempPath()) ("CryoFix-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$root\Data\Scripts" | Out-Null
function Invoke-DisplayTest([string]$Action, [bool]$ExpectSuccess = $true) {
    & "$root\CryoFixDisplay.exe" $Action
    if (($LASTEXITCODE -eq 0) -ne $ExpectSuccess) { throw "Unexpected status for $Action" }
}
$scripts = @('Data\Scripts\game\movie_proc.s','Data\Areas\BIOS91\Scripts\startup.cfg','Data\Areas\BIOS90\Scripts\scene90_2.cfg','Data\Scripts\description\weapon.cfg','Data\Scripts\menu\menu.s','Data\Scripts\menu\menu_options.s','Data\Scripts\menu\menu_gui.s','Data\Scripts\menu\menu_saveload.s','Data\Scripts\menu\menu_credits.s','Data\Scripts\gui\gui.cfg','Data\Scripts\gui\showevent.cfg','Data\Scripts\gui\video.cfg')
function Assert-Original {
    foreach ($file in @('config.cfg','Data\Scripts\init.cfg') + $scripts) {
        if ((Get-FileHash -LiteralPath "$root\$file").Hash -ne (Get-FileHash -LiteralPath "$GameDir\$file").Hash) {
            throw "Unexpected changes to $file"
        }
    }
}
try {
    foreach ($file in @('Cryostasis.exe','config.cfg','Data\Scripts\init.cfg') + $scripts) {
        New-Item -ItemType Directory -Path (Split-Path "$root\$file") -Force | Out-Null
        Copy-Item -LiteralPath "$GameDir\$file" -Destination "$root\$file"
    }
    Copy-Item -LiteralPath $Setup -Destination "$root\CryoFixDisplay.exe"
    Invoke-DisplayTest --preview
    Assert-Original
    Invoke-DisplayTest --apply
    Invoke-DisplayTest --safe
    $cfg = Get-Content -LiteralPath "$root\config.cfg" -Raw
    if ($cfg -notmatch '@v.sx = 800\b' -or $cfg -notmatch '@v.sy = 600\b' -or $cfg -notmatch '@r.aspectratio = 1.333333') { throw 'Safe mode failed' }
    Invoke-DisplayTest --restore
    Assert-Original
    '[Display]','Width=1280','Height=720','SkipLogos=0' | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
    Invoke-DisplayTest --apply
    $cfg = Get-Content -LiteralPath "$root\config.cfg" -Raw
    if ($cfg -notmatch '@v.sx = 1280\b' -or $cfg -notmatch '@v.sy = 720\b' -or $cfg -notmatch '@r.aspectratio = 1.777778') { throw 'Custom resolution failed' }
    $script = Get-Content -LiteralPath "$root\Data\Scripts\init.cfg" -Raw
    if ($script -notmatch 'r.windowed 1' -or $script -notmatch 'r.showlogos 1') { throw 'Startup flags failed' }
    if ($script -notmatch 'r\.fov 96\.41834') { throw 'Incorrect 16:9 camera' }
    $movie = Get-Content -LiteralPath "$root\$($scripts[0])" -Raw
    if ([regex]::Matches($movie, 'r\.fov = 96\.41834').Count -ne 2) { throw 'Camera reset regression' }
    $menu = "$root\Data\Scripts\menu\menu.s"
    $before = (Get-FileHash -LiteralPath $menu).Hash
    Invoke-DisplayTest --apply
    if ((Get-FileHash -LiteralPath $menu).Hash -ne $before) { throw 'Double scaling' }
    '[Display]','Width=1920','Height=810' | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
    Invoke-DisplayTest --apply
    if ((Get-Content -LiteralPath "$root\config.cfg" -Raw) -match '@v.sx = 1920\b' -and
        (Get-Content -LiteralPath "$root\config.cfg" -Raw) -match '@v.sy = 810\b') {
        if ((Get-Content -LiteralPath "$root\Data\Scripts\init.cfg" -Raw) -notmatch 'r\.fov 112\.32725') { throw 'Incorrect ultrawide camera' }
        if ((Get-Content -LiteralPath $menu -Raw) -notmatch 'mouse_pos_x - 512\)/0\.5625000') { throw 'Mouse mapping' }
        if ((Get-Content -LiteralPath "$root\Data\Scripts\gui\video.cfg" -Raw) -notmatch '2drect\.w = 768\.0000') { throw 'Movie fit' }
    }
    Add-Content -LiteralPath $menu -Value '// manual edit' -Encoding ascii
    Invoke-DisplayTest --apply $false
    Copy-Item -LiteralPath "$GameDir\Data\Scripts\menu\menu.s" -Destination $menu
    '[Display]','Width=99999','Height=99999' | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
    Invoke-DisplayTest --apply
    if ((Get-Content -LiteralPath "$root\config.cfg" -Raw) -match '99999') { throw 'Fallback failed' }
    Invoke-DisplayTest --restore
    Assert-Original
    $lock = [IO.File]::Open("$root\Data\Scripts\gui\video.cfg",'Open','Read','Read')
    try { Invoke-DisplayTest --apply $false } finally { $lock.Dispose() }
    Assert-Original
    Add-Content -LiteralPath "$root\config.cfg" -Value "@v.sx = 1000" -Encoding ascii
    Invoke-DisplayTest --apply $false
    Invoke-DisplayTest --restore
    Assert-Original
    'Display tests passed'
} finally {
    if ((Resolve-Path -LiteralPath $root).Path -eq $root -and (Split-Path $root -Leaf) -match '^CryoFix-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
