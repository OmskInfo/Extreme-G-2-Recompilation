param(
    [int]$Port = 8787
)

$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$env:OPENXG2_BRIDGE_HOST = '127.0.0.1'
$env:OPENXG2_BRIDGE_PORT = "$Port"

Write-Host "Starting the private bridge on 127.0.0.1:$Port..." -ForegroundColor Cyan
Write-Host 'Keep this window open. Copy the printed pairing code into the Android app.' -ForegroundColor Yellow
npm run dev
