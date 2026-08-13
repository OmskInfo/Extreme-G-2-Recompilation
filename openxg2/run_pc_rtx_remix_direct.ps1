param(
    [string]$SteamDir = "C:\Program Files (x86)\Steam\steamapps\common\Extreme-G 2",
    [string]$RuntimeDir = "$env:LOCALAPPDATA\OpenXG2\RtxRemixDirectRuntime",
    [ValidateSet("Original", "HD")]
    [string]$TextureMode = "HD",
    [ValidateSet("Original", "Extended", "Maximum")]
    [string]$ViewDistance = "Maximum",
    [ValidateRange(320, 7680)]
    [int]$Width = 1920,
    [ValidateRange(200, 4320)]
    [int]$Height = 1080,
    [ValidateSet(30, 60, 120)]
    [int]$Fps = 60,
    [ValidateSet("inherit", "0", "2", "4", "8")]
    [string]$AntiAliasing = "inherit",
    [switch]$RebuildStage,
    [switch]$StopExisting,
    [switch]$ShowTextureStatus,
    [switch]$RtxStyle,
    [switch]$RtxUi,
    [switch]$EnableModLab,
    [switch]$EnableLegacyTextureHook,
    [string]$RemixModDir = "",
    [string]$RemixModName = "OpenXG2-HD",
    [switch]$DisableRemixMod,
    [switch]$DisableWindowShim,
    [switch]$TraceTransforms,
    [switch]$CaptureCompatibility,
    [switch]$TraceDraws,
    [switch]$NoLaunch
)

$ErrorActionPreference = "Stop"

function Get-FullPath([string]$Path) {
    return [IO.Path]::GetFullPath($Path).TrimEnd('\')
}

function Assert-File([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Required file was not found: $Path"
    }
}

function Assert-Under([string]$Parent, [string]$Candidate) {
    $parentPath = (Get-FullPath $Parent) + '\'
    $candidatePath = Get-FullPath $Candidate
    if (-not $candidatePath.StartsWith($parentPath, [StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to use a path outside the runtime root: $candidatePath"
    }
}

function Assert-RemixModName([string]$Name) {
    if ([string]::IsNullOrWhiteSpace($Name) -or $Name -notmatch '^[A-Za-z0-9._-]+$') {
        throw "Invalid Remix mod name '$Name'. Use only letters, numbers, '.', '_' and '-'."
    }
}

function Get-RemixModFiles([string]$Path) {
    $files = @(Get-ChildItem -LiteralPath $Path -Recurse -File -ErrorAction Stop)
    if ($files.Count -eq 0) {
        throw "The Remix mod directory is empty: $Path"
    }
    $authoringFiles = @($files | Where-Object { $_.Extension -in '.usd', '.usda', '.usdc', '.dds', '.png', '.json' })
    if ($authoringFiles.Count -eq 0) {
        throw "The Remix mod directory contains no USD/material or texture files: $Path"
    }
    return $files
}

function Stop-ProcessUnder([string]$Root) {
    $rootPath = (Get-FullPath $Root) + '\'
    $names = @('xg2pc', 'NvRemixBridge', 'NvRemixLauncher32')
    foreach ($process in @(Get-Process -Name $names -ErrorAction SilentlyContinue)) {
        $path = $null
        try { $path = $process.MainModule.FileName } catch { }
        if ($path -and (Get-FullPath $path).StartsWith($rootPath, [StringComparison]::OrdinalIgnoreCase)) {
            Write-Host "Stopping staged process $($process.ProcessName) [$($process.Id)]"
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
        }
    }
    $deadline = (Get-Date).AddSeconds(5)
    do {
        $remaining = @(Get-Process -Name $names -ErrorAction SilentlyContinue | Where-Object {
            $path = $null
            try { $path = $_.MainModule.FileName } catch { }
            $path -and (Get-FullPath $path).StartsWith($rootPath, [StringComparison]::OrdinalIgnoreCase)
        })
        if ($remaining.Count -eq 0) { break }
        Start-Sleep -Milliseconds 100
    } while ((Get-Date) -lt $deadline)
}

function Stop-ProcessNamedUnder([string]$Root, [string]$Name) {
    $rootPath = (Get-FullPath $Root) + '\'
    foreach ($process in @(Get-Process -Name $Name -ErrorAction SilentlyContinue)) {
        $path = $null
        try { $path = $process.MainModule.FileName } catch { }
        if ($path -and (Get-FullPath $path).StartsWith($rootPath, [StringComparison]::OrdinalIgnoreCase)) {
            Write-Host "Stopping matching launcher $($process.ProcessName) [$($process.Id)]"
            Stop-Process -Id $process.Id -Force -ErrorAction SilentlyContinue
        }
    }
}

function Set-ProcessEnvironment([hashtable]$Values) {
    $previous = @{}
    foreach ($entry in $Values.GetEnumerator()) {
        $previous[$entry.Key] = [Environment]::GetEnvironmentVariable($entry.Key, 'Process')
        [Environment]::SetEnvironmentVariable($entry.Key, [string]$entry.Value, 'Process')
    }
    return $previous
}

function Restore-ProcessEnvironment([hashtable]$Previous) {
    foreach ($entry in $Previous.GetEnumerator()) {
        [Environment]::SetEnvironmentVariable($entry.Key, $entry.Value, 'Process')
    }
}

$scriptRoot = Get-FullPath $PSScriptRoot
$sourceRoot = Get-FullPath $SteamDir
$stageRoot = Get-FullPath $RuntimeDir
$localRoot = Get-FullPath "$env:LOCALAPPDATA\OpenXG2"
$rtxRoot = Join-Path $scriptRoot 'third_party\rtx-remix\remix-1.5.2\runtime'
$sourceExe = Join-Path $sourceRoot 'xg2pc.exe'
$stageExe = Join-Path $stageRoot 'xg2pc.exe'
$hdRoot = Join-Path $localRoot 'texture_pack'
$hdManifest = Join-Path $hdRoot 'installed-hd-manifest.json'
$hdReplacements = Join-Path $hdRoot 'replacements'
$hdGenerated = Join-Path $hdRoot 'generated_hd'
$stageTextureRoot = Join-Path $stageRoot 'OpenXG2TexturePack'
$stageRemixRoot = Join-Path $stageRoot 'rtx-remix'
$stageRemixModsRoot = Join-Path $stageRemixRoot 'mods'
$hdSourceDir = $null
$remixModSource = $null
$remixModFiles = @()
$stagedRemixModName = $null
$remixModStatus = 'no-mapped-mod'
$remixModFileCount = 0
$sourceWindowShim = Join-Path $scriptRoot 'engine\openxg2_window.dll'
$stageManifest = Join-Path $stageRoot 'openxg2_rtx_remix_direct_manifest.json'
$launchLog = Join-Path $stageRoot 'openxg2_rtx_remix_direct.log'
$traceFlag = Join-Path $stageRoot 'openxg2-trace-d3d9.flag'
$drawTraceFlag = Join-Path $stageRoot 'openxg2-trace-d3d9-draws.flag'

if (-not (Test-Path -LiteralPath $sourceRoot -PathType Container)) {
    throw "Steam game directory was not found: $sourceRoot"
}
Assert-File $sourceExe
foreach ($required in @(
    (Join-Path $rtxRoot 'd3d9.dll'),
    (Join-Path $rtxRoot 'NvRemixLauncher32.exe'),
    (Join-Path $rtxRoot '.trex\d3d9.dll'),
    (Join-Path $rtxRoot '.trex\NvRemixBridge.exe'),
    (Join-Path $sourceRoot 'DDraw.dll'),
    (Join-Path $sourceRoot 'dxwrapper.dll'),
    (Join-Path $sourceRoot 'dxwrapper.ini'),
    (Join-Path $sourceRoot 'openxg2_window.dll')
)) {
    Assert-File $required
}
Assert-File $sourceWindowShim

if (-not [string]::IsNullOrWhiteSpace($RemixModDir)) {
    Assert-RemixModName $RemixModName
    $remixModSource = Get-FullPath $RemixModDir
    if (-not (Test-Path -LiteralPath $remixModSource -PathType Container)) {
        throw "Remix mod directory was not found: $remixModSource"
    }
    $remixModFiles = @(Get-RemixModFiles $remixModSource)
}

if ($TextureMode -eq 'HD') {
    Assert-File $hdManifest
    foreach ($candidate in @($hdReplacements, $hdGenerated)) {
        $count = @(Get-ChildItem -LiteralPath $candidate -Filter '*.png' -File -ErrorAction SilentlyContinue).Count
        if ($count -gt 0) {
            $hdSourceDir = $candidate
            break
        }
    }
    if (-not $hdSourceDir) {
        throw "HD texture mode was requested, but no replacement PNGs were found in $hdReplacements or $hdGenerated"
    }
}

Assert-Under $localRoot $stageRoot
if ($stageRoot.Equals($sourceRoot, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'The direct Remix runtime must be isolated from the Steam install.'
}

if ($StopExisting) {
    Stop-ProcessUnder $stageRoot
    Stop-ProcessNamedUnder $sourceRoot 'Play Extreme G-2'
    Stop-ProcessNamedUnder $stageRoot 'Play Extreme G-2'
    Start-Sleep -Milliseconds 700
}

if ($RebuildStage -and (Test-Path -LiteralPath $stageRoot)) {
    Remove-Item -LiteralPath $stageRoot -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $stageRoot | Out-Null

$stageNeedsCopy = $RebuildStage -or -not (Test-Path -LiteralPath $stageExe -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $stageRoot 'd3d9.dll') -PathType Leaf) -or
    -not (Test-Path -LiteralPath $stageManifest -PathType Leaf)

if ($stageNeedsCopy) {
    Write-Host "Staging the current Steam files into $stageRoot ..."
    Copy-Item -Path (Join-Path $sourceRoot '*') -Destination $stageRoot -Recurse -Force

    # The staged copy inherits the working OpenXG2 wrapper, window shim, and game assets.
    # Remove only previous Remix-owned files before installing this profile's exact package.
    foreach ($name in @('d3d8to9.dll', 'd3d9.dll', 'NvRemixLauncher32.exe', 'openxg2_rtx_remix_manifest.json', 'openxg2_rtx_remix_direct_manifest.json', 'openxg2-trace-d3d9.flag', 'openxg2-trace-d3d9-draws.flag')) {
        Remove-Item -LiteralPath (Join-Path $stageRoot $name) -Force -ErrorAction SilentlyContinue
    }
    Remove-Item -LiteralPath (Join-Path $stageRoot '.trex') -Recurse -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath (Join-Path $stageRoot 'openxg2-texture-pack.flag') -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $stageTextureRoot -Recurse -Force -ErrorAction SilentlyContinue

    foreach ($file in @(Get-ChildItem -LiteralPath $rtxRoot -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $stageRoot $file.Name) -Force
    }
    Copy-Item -LiteralPath (Join-Path $rtxRoot '.trex') -Destination (Join-Path $stageRoot '.trex') -Recurse -Force

    if ($TextureMode -eq 'HD') {
        $stageReplacementDir = Join-Path $stageTextureRoot 'replacements'
        New-Item -ItemType Directory -Force -Path $stageReplacementDir | Out-Null
        Copy-Item -Path (Join-Path $hdSourceDir '*.png') -Destination $stageReplacementDir -Force
        $stagedTextureCount = @(Get-ChildItem -LiteralPath $stageReplacementDir -Filter '*.png' -File).Count
        if ($stagedTextureCount -lt 1) {
            throw "The staged HD texture directory is empty: $stageReplacementDir"
        }
    }
}

Remove-Item -LiteralPath $stageTextureRoot -Recurse -Force -ErrorAction SilentlyContinue
if ($TextureMode -eq 'HD') {
    $stageReplacementDir = Join-Path $stageTextureRoot 'replacements'
    New-Item -ItemType Directory -Force -Path $stageReplacementDir | Out-Null
    Copy-Item -Path (Join-Path $hdSourceDir '*.png') -Destination $stageReplacementDir -Force
    $stagedTextureCount = @(Get-ChildItem -LiteralPath $stageReplacementDir -Filter '*.png' -File).Count
    if ($stagedTextureCount -lt 1) {
        throw "The staged HD texture directory is empty: $stageReplacementDir"
    }
}

$stageRemixModPath = Join-Path $stageRemixModsRoot $RemixModName
if (-not [string]::IsNullOrWhiteSpace($remixModSource)) {
    Remove-Item -LiteralPath $stageRemixModPath -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory -Force -Path $stageRemixModsRoot | Out-Null
    Copy-Item -LiteralPath $remixModSource -Destination $stageRemixModPath -Recurse -Force
    $stagedRemixModFiles = @(Get-ChildItem -LiteralPath $stageRemixModPath -Recurse -File)
    if ($stagedRemixModFiles.Count -ne $remixModFiles.Count) {
        throw "The staged Remix mod file count does not match the source: $($remixModFiles.Count) -> $($stagedRemixModFiles.Count)"
    }
    $stagedRemixModName = $RemixModName
    $remixModStatus = 'mapped-mod-staged'
    $remixModFileCount = $stagedRemixModFiles.Count
    Write-Host "Mapped Remix mod staged: $stageRemixModPath ($($stagedRemixModFiles.Count) files)"
} elseif ($DisableRemixMod) {
    if (Test-Path -LiteralPath $stageRemixModPath) {
        Remove-Item -LiteralPath $stageRemixModPath -Recurse -Force
        Write-Host "Disabled staged Remix mod: $stageRemixModPath"
    }
    $remixModStatus = 'disabled'
} elseif (Test-Path -LiteralPath $stageRemixModPath -PathType Container) {
    $stagedRemixModFiles = @(Get-ChildItem -LiteralPath $stageRemixModPath -Recurse -File)
    if ($stagedRemixModFiles.Count -gt 0) {
        $stagedRemixModName = $RemixModName
        $remixModStatus = 'existing-mapped-mod-kept'
        $remixModFileCount = $stagedRemixModFiles.Count
        Write-Host "Keeping existing staged Remix mod: $stageRemixModPath ($($stagedRemixModFiles.Count) files)"
    }
}

$modLabPath = Join-Path $stageRoot 'OpenXG2ModTest.dll'
$modLabDisabledPath = Join-Path $stageRoot 'OpenXG2ModTest.dll.disabled'
if ($EnableModLab) {
    if ((Test-Path -LiteralPath $modLabDisabledPath -PathType Leaf) -and
        -not (Test-Path -LiteralPath $modLabPath -PathType Leaf)) {
        Move-Item -LiteralPath $modLabDisabledPath -Destination $modLabPath -Force
    }
    Write-Host 'ModLab is enabled for this staged launch.'
} elseif (Test-Path -LiteralPath $modLabPath -PathType Leaf) {
    Move-Item -LiteralPath $modLabPath -Destination $modLabDisabledPath -Force
    Write-Host 'ModLab is disabled for this staged launch; the normal enhancement chain remains enabled.'
}

$drawDistance = switch ($ViewDistance) {
    'Original' { '6000' }
    'Extended' { '12000' }
    'Maximum' { '18000' }
}
$fogScale = switch ($ViewDistance) {
    'Original' { '0.2' }
    'Extended' { '0.15' }
    'Maximum' { '0.1' }
}

$stageConfigPath = Join-Path $stageRoot 'dxwrapper.ini'
Copy-Item -LiteralPath (Join-Path $sourceRoot 'dxwrapper.ini') -Destination $stageConfigPath -Force
if (-not $DisableWindowShim) {
    Copy-Item -LiteralPath $sourceWindowShim -Destination (Join-Path $stageRoot 'openxg2_window.dll') -Force
}
if ($AntiAliasing -ne 'inherit') {
    $config = Get-Content -LiteralPath $stageConfigPath -Raw
    $config = [Regex]::Replace($config, '(?ms)(\[d3d9\].*?^AntiAliasing\s*=\s*)\d+', "`$1$AntiAliasing")
    Set-Content -LiteralPath $stageConfigPath -Value $config -Encoding Ascii
}

if ($TraceTransforms) {
    New-Item -ItemType File -Force -Path $traceFlag | Out-Null
} else {
    Remove-Item -LiteralPath $traceFlag -Force -ErrorAction SilentlyContinue
}

if ($TraceDraws) {
    New-Item -ItemType File -Force -Path $drawTraceFlag | Out-Null
} else {
    Remove-Item -LiteralPath $drawTraceFlag -Force -ErrorAction SilentlyContinue
}

$stageRtxConfig = Join-Path $stageRoot 'rtx.conf'
if ($CaptureCompatibility) {
    @(
        'rtx.captureInstances = True'
        'rtx.captureOverwriteExistingCapture = True'
        'rtx.captureShowMenuOnHotkey = True'
        'rtx.captureHotKey = CTRL, SHFT, Q'
        'rtx.useVertexCapture = True'
        'rtx.useVertexCapturedNormals = True'
        'rtx.useWorldMatricesForShaders = True'
    ) | Set-Content -LiteralPath $stageRtxConfig -Encoding Ascii
}

if ($DisableWindowShim) {
    $stageConfig = Get-Content -LiteralPath $stageConfigPath -Raw
    $stageConfig = [Regex]::Replace($stageConfig, '(?m)^LoadCustomDllPath\s*=.*$', 'LoadCustomDllPath          =')
    Set-Content -LiteralPath $stageConfigPath -Value $stageConfig -Encoding Ascii
}

$environment = [ordered]@{
    SteamAppId = '582260'
    SteamGameId = '582260'
    OPENXG2_TEXTURE_PACK = if ($TextureMode -eq 'HD') { '1' } else { '0' }
    OPENXG2_TEXTURE_PACK_DIR = if ($TextureMode -eq 'HD') { $stageTextureRoot } else { '' }
    OPENXG2_FPS = [string]$Fps
    OPENXG2_DRAW_DISTANCE = $drawDistance
    OPENXG2_FOG_SCALE = $fogScale
    OPENXG2_RTX_REMIX = '1'
    OPENXG2_RTX_REMIX_TEXTURE_HOOK = if ($EnableLegacyTextureHook) { '1' } else { '0' }
    OPENXG2_FRAME_TIMING = '1'
    OPENXG2_TEXTURE_STATUS = if ($ShowTextureStatus) { '1' } else { '0' }
    OPENXG2_RTX_STYLE = if ($RtxStyle) { '1' } else { '0' }
    OPENXG2_RTX_UI = if ($RtxUi) { '1' } else { '0' }
}

$arguments = @('-d1', '-i1', "-w$Width", "-h$Height", '-s90')
$runId = [guid]::NewGuid().ToString()
$runMarker = "RTX_DIRECT_RUN $runId"
Add-Content -LiteralPath (Join-Path $stageRoot 'openxg2-window.log') -Value $runMarker -Encoding Ascii
$manifest = [ordered]@{
    Profile = 'RtxRemixDirect'
    Created = Get-Date -Format o
    RunId = $runId
    SourceSteamDir = $sourceRoot
    RuntimeDir = $stageRoot
    Executable = $stageExe
    Arguments = $arguments
    TextureMode = $TextureMode
    TexturePackSource = if ($TextureMode -eq 'HD') { $hdSourceDir } else { $null }
    TexturePackDir = if ($TextureMode -eq 'HD') { $stageTextureRoot } else { $null }
    TexturePackStatus = if ($remixModStatus -in @('mapped-mod-staged', 'existing-mapped-mod-kept')) {
        'mapped-remix-mod-staged'
    } elseif ($TextureMode -eq 'HD' -and -not $EnableLegacyTextureHook) {
        'staged-only-remix-mapping-required'
    } elseif ($TextureMode -eq 'HD') {
        'legacy-hook-experimental'
    } else {
        'original-textures'
    }
    RemixMod = $stagedRemixModName
    RemixModSource = $remixModSource
    RemixModStatus = $remixModStatus
    RemixModFileCount = $remixModFileCount
    ViewDistance = $ViewDistance
    DrawDistance = $drawDistance
    FogScale = $fogScale
    Fps = $Fps
    AntiAliasing = $AntiAliasing
    ModLab = [bool]$EnableModLab
    LegacyTextureHook = [bool]$EnableLegacyTextureHook
    CaptureCompatibility = [bool]$CaptureCompatibility
    TraceDraws = [bool]$TraceDraws
    WindowShim = -not [bool]$DisableWindowShim
    Environment = $environment
    SourceExeSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $sourceExe).Hash
    StagedExeSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $stageExe).Hash
    RemixBridgeSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $stageRoot 'd3d9.dll')).Hash
    RemixRendererSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $stageRoot '.trex\d3d9.dll')).Hash
    DxWrapperSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $stageRoot 'dxwrapper.dll')).Hash
    WindowShimSha256 = (Get-FileHash -Algorithm SHA256 -LiteralPath (Join-Path $stageRoot 'openxg2_window.dll')).Hash
}
 $manifest | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $stageManifest -Encoding Ascii
if (-not $stageNeedsCopy) {
    Write-Host "Reusing existing staged files. Use -RebuildStage after changing Steam-side files or profile DLLs."
}

$previousEnvironment = Set-ProcessEnvironment $environment
try {
    if ($NoLaunch) {
        Write-Host 'Stage completed; launch skipped because -NoLaunch was supplied.'
        return
    }
    $game = Start-Process -FilePath $stageExe -ArgumentList $arguments -WorkingDirectory $stageRoot -PassThru
} finally {
    Restore-ProcessEnvironment $previousEnvironment
}

Add-Content -LiteralPath $launchLog -Value "$(Get-Date -Format o) Launched PID $($game.Id): $stageExe $($arguments -join ' ')"
Start-Sleep -Seconds 4
$game.Refresh()
if ($game.HasExited) {
    $tail = if (Test-Path -LiteralPath (Join-Path $stageRoot 'dxwrapper-xg2pc.log')) {
        (Get-Content -LiteralPath (Join-Path $stageRoot 'dxwrapper-xg2pc.log') -Tail 40) -join [Environment]::NewLine
    } else { 'No staged DxWrapper log was created.' }
    throw "The direct RTX profile exited during startup with code $($game.ExitCode).`n$tail"
}

Write-Host 'Direct RTX Remix profile is running.'
Write-Host "PID: $($game.Id)"
Write-Host "Runtime: $stageRoot"
Write-Host "Mode: $TextureMode | View: $ViewDistance | $Width x $Height | $Fps FPS presentation"
if ($stagedRemixModName) {
    Write-Host "Remix mod: $stagedRemixModName | $remixModStatus | $remixModFileCount files under rtx-remix\mods"
} else {
    Write-Host 'Remix mod: none selected; the profile is running with original captured materials.'
}
Write-Host "Verify: .\verify_pc_rtx_remix_direct.ps1 -RuntimeDir '$stageRoot'"
