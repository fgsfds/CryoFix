param(
    [Parameter(Mandatory)][string]$GameDir,
    [string]$TestExe = "$PSScriptRoot\..\build-zig\runtime_test.exe"
)
$ErrorActionPreference = 'Stop'
$TestExe = (Resolve-Path -LiteralPath $TestExe).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ("CryoFix-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path "$root\Data\Scripts" | Out-Null
$scripts = @('Data\Areas\BIOS90\Scripts\chronos.cfg','Data\Scripts\description\weapon.cfg','Data\Scripts\menu\menu.s','Data\Scripts\menu\menu_options.s','Data\Scripts\menu\menu_gui.s','Data\Scripts\menu\menu_saveload.s','Data\Scripts\menu\menu_credits.s','Data\Scripts\gui\gui.cfg','Data\Scripts\gui\showevent.cfg','Data\Scripts\gui\video.cfg','Data\Scripts\gui\showweapon.cfg','Data\Scripts\game\game.s')
function Invoke-Case([string[]]$Ini, [string[]]$Patterns, [bool]$Success = $true, [string[]]$Options = @()) {
    $Ini | Set-Content -LiteralPath "$root\CryoFix.ini" -Encoding ascii
    $output = & $TestExe @Options
    if (($LASTEXITCODE -eq 0) -ne $Success) { throw "Test failed ($LASTEXITCODE) $output" }
    foreach ($pattern in $Patterns) {
        if (!($output -join ' ').Contains($pattern)) { throw "Missing $pattern in $output" }
    }
}
Push-Location -LiteralPath $root
try {
    $files = @('Data\Scripts\description\Materials\Default\Menu.cfg','Data\Textures\Interface\Menu\mainmenu_background.dds','config.cfg','Data\Scripts\init.cfg','Data\Scripts\game\saveconfig.s') + $scripts
    $hashes = @{}
    foreach ($file in $files) {
        New-Item -ItemType Directory -Path (Split-Path "$root\$file") -Force | Out-Null
        $source = Join-Path $GameDir $file
        if (Test-Path -LiteralPath "$source.CryoFix.bak") { $source += '.CryoFix.bak' }
        Copy-Item -LiteralPath $source -Destination "$root\$file"
        $hashes[$file] = (Get-FileHash -LiteralPath $source).Hash
    }
    Invoke-Case @('[Display]','Resolution=1280x720','SkipLogos=0') @('1280x720 borderless, logos on','FOV 96.41834','viewmodel 68.38181','UI 75.00%', 'background=1')
    Invoke-Case @('[Display]','[Compatibility]','LowMemory=1') @('800x600','safe mode','transformed=0') -Options '--safe-mode'
    Invoke-Case @('[Compatibility]','LowMemory=1') @('low memory','Forced CPU=1 no fluids=1 low textures=1')
    Invoke-Case @('[Compatibility]','PhysXMode=3') @('Forced CPU=0 no fluids=0')
    Invoke-Case @('[Compatibility]','PhysXMode=2') @('Forced CPU=1 no fluids=1')
    Invoke-Case @('[Compatibility]','PhysXMode=1') @('CPU, keep fluids')
    Invoke-Case @('[Display]','Resolution=1280 X 720 ; test','SafeMode=1','[Widescreen]','HorPlus=0','ScaleViewmodel=0','FixUI=0','FitMovies=1') @('FOV 96.41834','viewmodel 68.38181','UI 100.00%', 'background=0','Movie fitting=0') -Options '--safe-mode-extra'
    Invoke-Case @('[Display]','Resolution=1280x720','[Widescreen]','FixUI=1','FitMovies=0') @('Movie fitting=1')
    Invoke-Case @('[Display]','Resolution=1280x720junk') @('Unsupported size')
    Invoke-Case @('[Display]','Resolution=99999x99999') @('Unsupported size')
    foreach ($file in $files) {
        if ((Get-FileHash -LiteralPath "$root\$file").Hash -ne $hashes[$file]) { throw "Changed $file" }
    }
    $profile = Join-Path $root 'CryoFix.user.cfg'
    try {
        (Get-Content -LiteralPath "$root\config.cfg") -replace '^\s*@v\.sx\s*=.*$', '@v.sx = 1..2' |
            Set-Content -LiteralPath $profile -Encoding ascii
        Invoke-Case @('[Display]') @('invalid setting') $false
    } finally { Remove-Item -LiteralPath $profile -ErrorAction SilentlyContinue }
    # A modified background must retain the centered UI without serving the generated DDS.
    Add-Content -LiteralPath "$root\Data\Textures\Interface\Menu\mainmenu_background.dds" -Value 'test'
    Invoke-Case @('[Display]','Resolution=1280x720') @('UI 75.00%', 'background=0')
    Add-Content -LiteralPath "$root\Data\Scripts\menu\menu.s" -Value '// edit'
    Invoke-Case @('[Display]') @('Unrecognized script') $false
    Invoke-Case @('[Display]') @('800x600','safe mode','transformed=0') -Options '--safe-mode'
    'Runtime profile and virtual file tests passed'
} finally {
    Pop-Location
    if ($root -eq (Join-Path ([IO.Path]::GetTempPath()) (Split-Path $root -Leaf)) -and
        (Split-Path $root -Leaf) -match '^CryoFix-[a-f0-9]{32}$') {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
