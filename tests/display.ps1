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
function Get-OriginalFile([string]$File) {
    $path = Join-Path $GameDir $File
    if (Test-Path -LiteralPath "$path.CryoFix.bak") { return "$path.CryoFix.bak" }
    return $path
}
function Assert-MenuLayout([string]$Path, [int]$Pairs) {
    $body = Get-Content -LiteralPath $Path -Raw
    if ([regex]::Matches($body, '2drect\.y = 97\s+2drect\.w = 1024\s+2drect\.h = 128').Count -ne 2) {
        throw 'Logo no longer overlaps the dark panel'
    }
    $background = ($body -split 'procedure RenderMenu_Background')[1].Split('}')[0]
    if ($background.Contains('color_rgba 6, 8, 10, 255') -or
        [regex]::Matches($background, 'current_shader "Background_Main"').Count -ne 2 * $Pairs -or
        $background -notmatch 'tx_mapping.x1 = 0\s+tx_mapping.x2 = 1\s*$') {
        throw 'Menu margin fill or texture coordinate reset failed'
    }
}
function Assert-Original {
    foreach ($file in @('config.cfg','Data\Scripts\init.cfg') + $scripts) {
        if ((Get-FileHash -LiteralPath "$root\$file").Hash -ne (Get-FileHash -LiteralPath (Get-OriginalFile $file)).Hash) {
            throw "Unexpected changes to $file"
        }
    }
}
try {
    foreach ($file in @('Cryostasis.exe','config.cfg','Data\Scripts\init.cfg') + $scripts) {
        New-Item -ItemType Directory -Path (Split-Path "$root\$file") -Force | Out-Null
        Copy-Item -LiteralPath (Get-OriginalFile $file) -Destination "$root\$file"
    }
    Copy-Item -LiteralPath $Setup -Destination "$root\CryoFixDisplay.exe"
    $exe = "$root\Cryostasis.exe"
    $stock = (Get-FileHash -LiteralPath $exe).Hash
    $image = [IO.File]::ReadAllBytes($exe)
    $flags = [BitConverter]::ToInt32($image,60) + 22
    $image[$flags] = $image[$flags] -bor 32
    [IO.File]::WriteAllBytes($exe,$image)
    Invoke-DisplayTest --apply $false
    Assert-Original
    Copy-Item -LiteralPath (Get-OriginalFile 'Cryostasis.exe') -Destination $exe
    foreach ($mode in 3,1,2) {
        '[Compatibility]',"PhysXMode=$mode" | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
        Invoke-DisplayTest --apply
        $cfg = Get-Content -LiteralPath "$root\config.cfg" -Raw
        $hardware = [int]($mode -eq 3)
        $fluids = [int]($mode -ne 2)
        if (!$cfg.Contains("@p.hardware = $hardware") -or !$cfg.Contains("@p.fluids = $fluids")) { throw 'PhysX profile mismatch' }
    }
    Invoke-DisplayTest --restore
    '[Compatibility]','PhysXMode=0' | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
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
    Assert-MenuLayout $menu 3
    $before = (Get-FileHash -LiteralPath $menu).Hash
    Invoke-DisplayTest --apply
    if ((Get-FileHash -LiteralPath $menu).Hash -ne $before) { throw 'Double scaling' }
    '[Display]','Width=1920','Height=810' | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
    Invoke-DisplayTest --apply
    if ((Get-Content -LiteralPath "$root\config.cfg" -Raw) -match '@v.sx = 1920\b' -and
        (Get-Content -LiteralPath "$root\config.cfg" -Raw) -match '@v.sy = 810\b') {
        Assert-MenuLayout $menu 6
        if ((Get-Content -LiteralPath "$root\Data\Scripts\init.cfg" -Raw) -notmatch 'r\.fov 112\.32725') { throw 'Incorrect ultrawide camera' }
        if ((Get-Content -LiteralPath $menu -Raw) -notmatch 'mouse_pos_x - 512\)/0\.5625000') { throw 'Mouse mapping' }
        if ((Get-Content -LiteralPath "$root\Data\Scripts\gui\video.cfg" -Raw) -notmatch '2drect\.w = 768\.0000') { throw 'Movie fit' }
    }
    Add-Content -LiteralPath $menu -Value '// manual edit' -Encoding ascii
    Invoke-DisplayTest --apply $false
    Copy-Item -LiteralPath (Get-OriginalFile 'Data\Scripts\menu\menu.s') -Destination $menu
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
    $configPath = "$root\config.cfg"
    $high = (Get-Content -LiteralPath $configPath -Raw) -replace '(@r\.(?:diffusemap|normalmap|specularmap) = )\d', '$1HIGH'
    $high = $high.Replace('HIGH','0').Replace('@r.antialiasing = 0','@r.antialiasing = 1').Replace('@r.waterreflection = 0','@r.waterreflection = 1')
    [IO.File]::WriteAllText($configPath, $high)
    Invoke-DisplayTest --low-memory
    $low = Get-Content -LiteralPath $configPath -Raw
    foreach ($key in 'r.diffusemap','r.normalmap','r.specularmap','r.antialiasing','r.waterreflection','p.hardware','p.fluids') {
        $value = if ($key.EndsWith('map')) { 2 } else { 0 }
        if (!$low.Contains("@$key = $value")) { throw "Recovery failed for $key" }
    }
    Invoke-DisplayTest --restore
    Assert-Original
    if ((Get-FileHash -LiteralPath $exe).Hash -ne $stock) { throw 'Game executable changed' }
    'Display and compatibility tests passed'
} finally {
    if ((Resolve-Path -LiteralPath $root).Path -eq $root -and (Split-Path $root -Leaf) -match '^CryoFix-[0-9a-f]{32}$') {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
