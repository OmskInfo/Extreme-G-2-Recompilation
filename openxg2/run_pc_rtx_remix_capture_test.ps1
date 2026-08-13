$ErrorActionPreference = 'Stop'
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$runtime = Join-Path $env:LOCALAPPDATA 'OpenXG2\RtxRemixCaptureTestRuntime'
& (Join-Path $scriptRoot 'run_pc_rtx_remix_direct.ps1') `
    -RuntimeDir $runtime `
    -StopExisting `
    -RebuildStage `
    -TextureMode Original `
    -ViewDistance Maximum `
    -Width 1920 `
    -Height 1080 `
    -Fps 60 `
    -CaptureCompatibility `
    -TraceTransforms `
    -TraceDraws
Write-Host "Capture runtime: $runtime"
Write-Host 'Use Alt+X -> Developer Settings -> Enhancements -> Capture Scene.'
Write-Host 'Capture a menu scene first, then run verify_pc_rtx_remix_capture.ps1.'
