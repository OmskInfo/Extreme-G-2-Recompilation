param(
    [string]$BridgeUrl = 'http://127.0.0.1:8787'
)

$ErrorActionPreference = 'Stop'
$project = Join-Path $PSScriptRoot '..\desktop-monitor\CodexBridgeMonitor.csproj'
$project = [IO.Path]::GetFullPath($project)
$executable = Join-Path (Split-Path $project) 'bin\Release\net8.0-windows\CodexBridgeMonitor.exe'

if (-not (Test-Path -LiteralPath $executable)) {
    & (Join-Path $PSScriptRoot 'build-monitor.ps1')
}

Start-Process -FilePath $executable -ArgumentList @($BridgeUrl)
