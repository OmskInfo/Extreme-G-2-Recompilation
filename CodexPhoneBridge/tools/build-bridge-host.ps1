$ErrorActionPreference = 'Stop'

$project = Join-Path $PSScriptRoot '..\bridge-host\CodexBridgeHost.csproj'
$project = [IO.Path]::GetFullPath($project)
if (-not (dotnet --list-sdks)) {
    throw 'The .NET SDK is required. Install .NET 8 SDK, then open a new PowerShell window.'
}

dotnet build $project -c Release
$output = Join-Path (Split-Path $project) 'bin\Release\net8.0-windows\CodexBridgeHost.exe'
Write-Host "Bridge host executable: $output"
