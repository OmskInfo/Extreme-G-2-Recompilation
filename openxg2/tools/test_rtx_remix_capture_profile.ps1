$ErrorActionPreference = 'Stop'

$projectRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..')).TrimEnd('\')

function Assert-True([bool]$Condition, [string]$Message) {
    if (-not $Condition) {
        throw "Assertion failed: $Message"
    }
}

function Parse-PowerShellFile([string]$Path) {
    $tokens = $null
    $errors = $null
    $ast = [System.Management.Automation.Language.Parser]::ParseFile(
        $Path,
        [ref]$tokens,
        [ref]$errors)
    Assert-True ($errors.Count -eq 0) "PowerShell parse errors in $Path"
    return $ast
}

$directPath = Join-Path $projectRoot 'run_pc_rtx_remix_direct.ps1'
$capturePath = Join-Path $projectRoot 'run_pc_rtx_remix_capture_test.ps1'
$restorePath = Join-Path $projectRoot 'restore_pc_rtx_remix_direct.ps1'
$validatorPath = Join-Path $projectRoot 'tools\validate_rtx_remix_capture.ps1'
$verifierPath = Join-Path $projectRoot 'verify_pc_rtx_remix_capture.ps1'
$captureRestorePath = Join-Path $projectRoot 'restore_pc_rtx_remix_capture.ps1'

foreach ($path in @($directPath, $capturePath, $restorePath, $validatorPath, $verifierPath, $captureRestorePath)) {
    Assert-True (Test-Path -LiteralPath $path -PathType Leaf) "Missing profile script: $path"
    [void](Parse-PowerShellFile $path)
}

$directText = Get-Content -LiteralPath $directPath -Raw
$captureText = Get-Content -LiteralPath $capturePath -Raw
$restoreText = Get-Content -LiteralPath $restorePath -Raw
$validatorText = Get-Content -LiteralPath $validatorPath -Raw
$verifierText = Get-Content -LiteralPath $verifierPath -Raw
$captureRestoreText = Get-Content -LiteralPath $captureRestorePath -Raw

Assert-True ($directText.Contains('[switch]$CaptureCompatibility')) 'Direct profile lacks CaptureCompatibility switch.'
Assert-True ($directText.Contains('[switch]$TraceDraws')) 'Direct profile lacks TraceDraws switch.'
Assert-True ($directText.Contains('RtxRemixDirectRuntime')) 'Normal profile default runtime changed unexpectedly.'
Assert-True ($captureText.Contains('RtxRemixCaptureTestRuntime')) 'Capture profile is not isolated.'
Assert-True ($captureText.Contains('-CaptureCompatibility')) 'Capture profile does not enable capture compatibility.'
Assert-True ($captureText.Contains('-TraceTransforms')) 'Capture profile does not enable transform tracing.'
Assert-True ($captureText.Contains('-TraceDraws')) 'Capture profile does not enable draw tracing.'
Assert-True ($restoreText.Contains('RemoveRuntime')) 'Restore script lost its marked-runtime removal option.'
Assert-True ($directText.Contains('Program Files (x86)\Steam')) 'Direct profile no longer identifies the Steam source path.'
Assert-True (-not $captureText.Contains('Program Files (x86)\Steam')) 'Capture profile hard-codes the Steam source path.'
Assert-True ($validatorText.Contains(".usd")) 'Capture validator does not scan USD scene output.'
Assert-True ($validatorText.Contains(".dds")) 'Capture validator does not scan DDS texture output.'
Assert-True ($verifierText.Contains('CaptureCompatibility')) 'Capture verifier does not validate the opt-in profile.'
Assert-True ($verifierText.Contains('validate_rtx_remix_capture.ps1')) 'Capture verifier does not run the validator.'
Assert-True ($captureRestoreText.Contains('RtxRemixCaptureTestRuntime')) 'Capture restore wrapper is not isolated.'

$validatorTestRoot = Join-Path $env:TEMP ('OpenXG2-RtxCaptureValidator-' + [guid]::NewGuid().ToString())
try {
    $captureDirectory = Join-Path $validatorTestRoot 'rtx-remix\captures'
    New-Item -ItemType Directory -Force -Path $captureDirectory | Out-Null

    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $validatorPath -RuntimeDir $validatorTestRoot
    $noneExit = $LASTEXITCODE
    Set-Content -LiteralPath (Join-Path $captureDirectory 'test.usda') -Value '#usda 1.0' -Encoding Ascii
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $validatorPath -RuntimeDir $validatorTestRoot
    $partialExit = $LASTEXITCODE
    Set-Content -LiteralPath (Join-Path $captureDirectory 'test.dds') -Value 'DDS' -Encoding Ascii
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $validatorPath -RuntimeDir $validatorTestRoot
    $completeExit = $LASTEXITCODE

    Assert-True ($noneExit -eq 3) "Empty capture validation returned $noneExit instead of 3."
    Assert-True ($partialExit -eq 2) "Partial capture validation returned $partialExit instead of 2."
    Assert-True ($completeExit -eq 0) "Complete capture validation returned $completeExit instead of 0."
} finally {
    Remove-Item -LiteralPath $validatorTestRoot -Recurse -Force -ErrorAction SilentlyContinue
}

Write-Host 'PowerShell parse tests passed'
Write-Host 'capture profile isolation tests passed'
Write-Host 'capture validator state tests passed'
