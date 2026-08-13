param(
    [string]$RuntimeDir = "$env:LOCALAPPDATA\OpenXG2\RtxRemixCaptureTestRuntime",
    [ValidateRange(1, 120)]
    [int]$WaitSeconds = 30
)

$ErrorActionPreference = 'Stop'
$runtimeRoot = [IO.Path]::GetFullPath($RuntimeDir).TrimEnd('\')
$stageExe = [IO.Path]::GetFullPath((Join-Path $runtimeRoot 'xg2pc.exe'))
$manifestPath = Join-Path $runtimeRoot 'openxg2_rtx_remix_direct_manifest.json'
$validator = Join-Path $PSScriptRoot 'tools\validate_rtx_remix_capture.ps1'
$deadline = (Get-Date).AddSeconds($WaitSeconds)

if (-not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
    throw "Capture manifest was not found: $manifestPath"
}
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if (-not [bool]$manifest.CaptureCompatibility) {
    throw 'The staged manifest was not created with -CaptureCompatibility.'
}
if (-not [bool]$manifest.TraceDraws) {
    throw 'The staged manifest was not created with -TraceDraws.'
}
foreach ($flag in @('openxg2-trace-d3d9.flag', 'openxg2-trace-d3d9-draws.flag')) {
    if (-not (Test-Path -LiteralPath (Join-Path $runtimeRoot $flag) -PathType Leaf)) {
        throw "Capture diagnostic flag is missing: $flag"
    }
}

function Get-ProcessPath($Process) {
    try { return [IO.Path]::GetFullPath($Process.MainModule.FileName) } catch { return $null }
}

$game = $null
$bridge = $null
do {
    foreach ($candidate in @(Get-Process -Name xg2pc -ErrorAction SilentlyContinue)) {
        if ((Get-ProcessPath $candidate) -ieq $stageExe) { $game = $candidate; break }
    }
    foreach ($candidate in @(Get-Process -Name NvRemixBridge -ErrorAction SilentlyContinue)) {
        $candidatePath = Get-ProcessPath $candidate
        if ($candidatePath -and $candidatePath.StartsWith($runtimeRoot + '\', [StringComparison]::OrdinalIgnoreCase)) {
            $bridge = $candidate
            break
        }
    }
    if ($game -and $bridge) { break }
    Start-Sleep -Milliseconds 500
} while ((Get-Date) -lt $deadline)

if (-not $game) { throw "Staged xg2pc.exe did not start within $WaitSeconds seconds." }
if ($game.HasExited -or -not $game.Responding) { throw 'Staged xg2pc.exe is not responding.' }
if (-not $bridge) { throw "Staged NvRemixBridge.exe did not start within $WaitSeconds seconds." }
if ($bridge.HasExited -or -not $bridge.Responding) { throw 'Staged NvRemixBridge.exe is not responding.' }

$expectedModules = @{
    'd3d9.dll' = [IO.Path]::GetFullPath((Join-Path $runtimeRoot 'd3d9.dll'))
    'DDraw.dll' = [IO.Path]::GetFullPath((Join-Path $runtimeRoot 'DDraw.dll'))
    'dxwrapper.dll' = [IO.Path]::GetFullPath((Join-Path $runtimeRoot 'dxwrapper.dll'))
}
$moduleDeadline = (Get-Date).AddSeconds([Math]::Min($WaitSeconds, 15))
$missingModules = @($expectedModules.Keys)
do {
    try { $game.Refresh() } catch { $game = $null; break }
    if ($game.HasExited) { $game = $null; break }
    try {
        $modules = @((Get-Process -Id $game.Id).Modules)
    } catch {
        $modules = @()
    }
    $missingList = New-Object System.Collections.Generic.List[string]
    foreach ($entry in $expectedModules.GetEnumerator()) {
        $found = $false
        foreach ($module in $modules) {
            if ($module.ModuleName -ieq $entry.Key -and
                ([IO.Path]::GetFullPath($module.FileName) -ieq $entry.Value)) {
                $found = $true
                break
            }
        }
        if (-not $found) {
            $missingList.Add([string]$entry.Key)
        }
    }
    $missingModules = @($missingList)
    if ($missingModules.Count -eq 0) { break }
    Start-Sleep -Milliseconds 250
} while ((Get-Date) -lt $moduleDeadline)
if (-not $game) {
    throw 'Staged xg2pc.exe exited before module validation completed.'
}
if ($missingModules.Count -gt 0) {
    throw "Staged xg2pc did not load local modules: $($missingModules -join ', ')."
}

$rtxConfig = Join-Path $runtimeRoot 'rtx.conf'
if (-not (Test-Path -LiteralPath $rtxConfig -PathType Leaf)) {
    throw "Capture runtime config was not staged: $rtxConfig"
}
$configText = Get-Content -LiteralPath $rtxConfig -Raw
foreach ($setting in @(
    'rtx.captureInstances = True',
    'rtx.captureOverwriteExistingCapture = True',
    'rtx.captureShowMenuOnHotkey = True',
    'rtx.useVertexCapture = True'
)) {
    if ($configText.IndexOf($setting, [StringComparison]::OrdinalIgnoreCase) -lt 0) {
        throw "Capture runtime config is missing: $setting"
    }
}

$validationPath = Join-Path $runtimeRoot 'capture_validation.json'
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $validator -RuntimeDir $runtimeRoot -OutputJson $validationPath
$validationExit = $LASTEXITCODE
$validation = Get-Content -LiteralPath $validationPath -Raw | ConvertFrom-Json

Write-Host 'Verified RTX Remix capture profile:'
Write-Host "  Game:  $stageExe"
Write-Host "  PID:   $($game.Id)"
Write-Host "  Remix: $($bridge.Id) [$((Get-ProcessPath $bridge))]"
Write-Host "  Capture status: $($validation.status)"
Write-Host "  Scene files: $($validation.sceneFiles)"
Write-Host "  Texture files: $($validation.textureFiles)"
Write-Host "  Transform log: $(Join-Path $runtimeRoot 'openxg2-d3d9-transforms.log')"
Write-Host "  Draw log:      $(Join-Path $runtimeRoot 'openxg2-d3d9-draws.log')"

foreach ($logName in @('openxg2-d3d9-transforms.log', 'openxg2-d3d9-draws.log')) {
    $logPath = Join-Path $runtimeRoot $logName
    if (Test-Path -LiteralPath $logPath -PathType Leaf) {
        Write-Host "Recent $logName entries:"
        Get-Content -LiteralPath $logPath -Tail 6
    } else {
        Write-Warning "Diagnostic log has not been created yet: $logPath"
    }
}

if ($validationExit -eq 0) {
    Write-Host 'Capture output is complete: USD-family scene plus DDS textures are present.'
} elseif ($validationExit -eq 2) {
    Write-Warning 'Capture output is partial: only one required capture category is present.'
} else {
    Write-Warning 'No USD-family scene or DDS capture output is present yet. The profile itself is running.'
}
