param(
    [switch]$RemoveRuntime
)

$ErrorActionPreference = 'Stop'
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$runtime = Join-Path $env:LOCALAPPDATA 'OpenXG2\RtxRemixCaptureTestRuntime'
& (Join-Path $scriptRoot 'restore_pc_rtx_remix_direct.ps1') `
    -RuntimeDir $runtime `
    -RemoveRuntime:$RemoveRuntime
