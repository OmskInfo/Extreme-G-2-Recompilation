[CmdletBinding()]
param(
    [string]$Root = (Split-Path -Parent $PSScriptRoot),
    [string]$LauncherExe = '',
    [string]$RecompExe = '',
    [string]$OutputDirectory = ''
)

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path -LiteralPath $Root).Path
if ([string]::IsNullOrWhiteSpace($LauncherExe)) {
    $LauncherExe = Join-Path $Root 'launcher\build\extreme_g2_launcher.exe'
}
if ([string]::IsNullOrWhiteSpace($RecompExe)) {
    $RecompExe = Join-Path $Root 'app\build\xg2.exe'
    if (-not (Test-Path -LiteralPath $RecompExe)) {
        $RecompExe = Join-Path $Root 'build_custom\xg2.exe'
    }
}
if ([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $OutputDirectory = Join-Path $Root 'release'
}

$stage = Join-Path $OutputDirectory 'Extreme-G-2-Recompilation-v0.1.0-alpha.1'
$zip = Join-Path $OutputDirectory 'Extreme-G-2-Recompilation-v0.1.0-alpha.1.zip'
$extracted = Join-Path $Root 'extracted'
$runtimeNames = @(
    'SDL2.dll',
    'dxcompiler.dll',
    'dxil.dll',
    'libgcc_s_seh-1.dll',
    'libstdc++-6.dll',
    'libwinpthread-1.dll'
)

foreach ($required in @($LauncherExe, $RecompExe, (Join-Path $extracted 'full_code.bin'))) {
    if (-not (Test-Path -LiteralPath $required -PathType Leaf)) {
        throw "Required release input is missing: $required"
    }
}

if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force }
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
New-Item -ItemType Directory -Path $stage -Force | Out-Null

Copy-Item -LiteralPath $LauncherExe -Destination (Join-Path $stage 'Extreme-G 2 Launcher.exe')
Copy-Item -LiteralPath $RecompExe -Destination (Join-Path $stage 'xg2.exe')
Copy-Item -LiteralPath $extracted -Destination (Join-Path $stage 'extracted') -Recurse
foreach ($runtimeName in $runtimeNames) {
    $runtimePath = Join-Path (Split-Path -Parent $RecompExe) $runtimeName
    if (-not (Test-Path -LiteralPath $runtimePath -PathType Leaf)) {
        $runtimePath = Join-Path $Root $runtimeName
    }
    if (-not (Test-Path -LiteralPath $runtimePath -PathType Leaf)) {
        throw "Required runtime DLL is missing: $runtimeName"
    }
    Copy-Item -LiteralPath $runtimePath -Destination (Join-Path $stage $runtimeName)
}
Copy-Item -LiteralPath (Join-Path $Root 'release\README.txt') -Destination (Join-Path $stage 'README.txt')

$romFiles = Get-ChildItem -LiteralPath $stage -Recurse -File |
    Where-Object { $_.Extension.ToLowerInvariant() -in @('.n64', '.z64', '.v64') }
if ($romFiles) {
    throw "Release staging contains a ROM file: $($romFiles[0].FullName)"
}

Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip -CompressionLevel Optimal
$zipHash = Get-FileHash -LiteralPath $zip -Algorithm SHA256
Write-Host "Created $zip"
Write-Host "SHA256 $($zipHash.Hash)"
