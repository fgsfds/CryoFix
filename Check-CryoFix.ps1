param([string]$GameDir = $PSScriptRoot)
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $GameDir).FullName
$foundExe = $false
foreach ($name in 'Cryostasis.exe','Cryostasis_laa.exe','Cryostasis_gog.exe') {
    $exe = Join-Path $root $name
    if (![IO.File]::Exists($exe)) { continue }
    $foundExe = $true
    $name
    $hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
    "SHA256 $hash"
    if ($hash -in @('91f52120b53cfa789d63b26ed68cd2dbf3f8ac8ad825f4ddf7d730efa8779b43',
                     'fd29b35b26170c61b2f575bce1eaf66931800378e08dde6e729904362b3036db',
                     'd59423801c7a5d18f24b7ce0b8bc2401a7ad4ab63952205996364720ec3d856a')) {
        'Steam build recognized'
    } elseif ($hash -eq '0d0bff0be350dfb47f233d63d2271bc0fcc33d3107bf94df86c90a8b6cd29337') {
        Write-Warning 'Steam rejected this LAA-modified build with application load error 3:0000065432. Restore the original executable.'
    } elseif ($hash -in @('05020a0c4d0cb46639afba6715ac6bf51b7847fef68950eb85af368f7d66c905',
                         '461998ec6c7691a28a02cba18cd279bc36c81e55b9c0c58eb150045045f88deb')) {
        'GOG build recognized'
    } else { Write-Warning 'Unknown executable. Diagnostics only.' }
    $image = [IO.File]::ReadAllBytes($exe)
    $pe = [BitConverter]::ToInt32($image, 60)
    if ([BitConverter]::ToUInt16($image, $pe + 4) -ne 332) { throw 'Expected x86 executable.' }
    "Large Address Aware = $([bool]([BitConverter]::ToUInt16($image, $pe + 22) -band 32))"
}
if (!$foundExe) { throw 'No Cryostasis executable found.' }
$system = if ([Environment]::Is64BitOperatingSystem) { 'SysWOW64' } else { 'System32' }
$dirs = @($root, "$env:windir\$system", $env:windir) + ($env:Path -split ';')
$missing = @()
foreach ($dll in 'PhysXLoader.dll','d3dx9_39.dll','NxCooking.dll','NxCharacter.dll','fmodex.dll','fmod_event.dll','d3dx10_39.dll') {
    $found = foreach ($dir in $dirs) {
        if (!$dir -or $dir.Trim('"') -notmatch '^[A-Za-z]:\\') { continue }
        $candidate = [IO.Path]::Combine($dir.Trim('"'), $dll)
        if ([IO.File]::Exists($candidate)) { $candidate; break }
    }
    if ($found) { "Found $found" }
    elseif ($dll -eq 'd3dx10_39.dll') { Write-Warning 'Missing optional Direct3D 10 helper.' }
    else { Write-Warning "Missing $dll"; $missing += $dll }
}
if (!(Test-Path -LiteralPath (Join-Path $root 'dinput8.dll'))) { Write-Warning 'CryoFix DLL missing.' }
$menu = Join-Path $root 'Data\Scripts\menu\menu.s'
if ((Get-Content -LiteralPath $menu -TotalCount 1) -match '^// CryoFix ') {
    Write-Warning 'Legacy generated scripts detected. Restore original game files before using runtime overrides.'
}
$ini = Join-Path $root 'CryoFix.ini'
if (Test-Path -LiteralPath $ini) {
    'Requested runtime overrides'
    Get-Content -LiteralPath $ini | Where-Object { $_ -match '^(Resolution|Borderless|SkipLogos|ShowFPS|FPSLimit|EnableLogging|EnableCrashDumps|BaseFOV|FixUI|RawMouseInput|FollowDefaultDevice|PhysXMode|LowMemory|CheckLAAPatch)\s*=' }
}
$profile = Join-Path $root 'CryoFix.user.cfg'
if (!(Test-Path -LiteralPath $profile)) { $profile = Join-Path $root 'config.cfg' }
"Preferences before overrides ($profile)"
Get-Content -LiteralPath $profile | Where-Object { $_ -match '^@(r\.shadermodel|p\.hardware|p\.fluids)\s*=' }
$log = Join-Path $root 'CryoFix.log'
if (Test-Path -LiteralPath $log) {
    'Most recent recorded runtime status and window'
    Get-Content -LiteralPath $log -Tail 300 |
        Where-Object { $_ -match '\] (Runtime (\d+x|overrides disabled|file overrides unavailable)|Client \d+x)' } |
        Select-Object -Last 2
}
if ($missing.Count) { throw 'Required files missing from the checked locations.' }
