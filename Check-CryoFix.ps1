param([string]$GameDir = $PSScriptRoot)
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $GameDir).FullName
$exe = Join-Path $root 'Cryostasis.exe'
$hash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
"SHA256 $hash"
if ($hash -eq '91f52120b53cfa789d63b26ed68cd2dbf3f8ac8ad825f4ddf7d730efa8779b43') {
    'Steam build recognized'
} elseif ($hash -eq '0d0bff0be350dfb47f233d63d2271bc0fcc33d3107bf94df86c90a8b6cd29337') {
    Write-Warning 'Steam rejected this LAA-modified build with application load error 3:0000065432. Restore the original executable.'
} else { Write-Warning 'Unknown executable. Diagnostics only.' }
$image = [IO.File]::ReadAllBytes($exe)
$pe = [BitConverter]::ToInt32($image, 60)
if ([BitConverter]::ToUInt16($image, $pe + 4) -ne 332) { throw 'Expected x86 executable.' }
"Large Address Aware = $([bool]([BitConverter]::ToUInt16($image, $pe + 22) -band 32))"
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
$config = @{}
foreach ($line in Get-Content -LiteralPath (Join-Path $root 'config.cfg')) {
    if ($line -match '^@([\w.]+)\s*=\s*([\d.]+)') { $config[$Matches[1]] = $Matches[2] }
}
$config.GetEnumerator() | Where-Object { $_.Key -in 'v.sx','v.sy','r.aspectratio','r.shadermodel','p.hardware','p.fluids' } |
    Sort-Object Key | ForEach-Object { "$($_.Key) = $($_.Value)" }
if ($config['v.sy'] -and [double]$config['v.sy'] -gt 0 -and $config['v.sx'] -and $config['r.aspectratio']) {
    $ratio = [double]$config['v.sx'] / [double]$config['v.sy']
    if ([Math]::Abs($ratio - [double]$config['r.aspectratio']) -gt 0.005) {
        Write-Warning 'Resolution and configured aspect ratio differ.'
    }
}
if ($missing.Count) { throw 'Required files missing from the checked locations.' }
