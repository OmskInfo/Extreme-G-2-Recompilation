$ErrorActionPreference = 'Stop'

$project = Join-Path $PSScriptRoot '..\desktop-monitor\CodexBridgeMonitor.csproj'
$project = [IO.Path]::GetFullPath($project)
$sdk = dotnet --list-sdks
if (-not $sdk) {
    throw 'The .NET SDK is required. Install .NET 8 SDK, then open a new PowerShell window.'
}

dotnet build $project -c Release
$output = Join-Path (Split-Path $project) 'bin\Release\net8.0-windows\CodexBridgeMonitor.exe'
Write-Host "Monitor executable: $output"
