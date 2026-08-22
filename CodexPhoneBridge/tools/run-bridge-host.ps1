$ErrorActionPreference = 'Stop'

$project = Join-Path $PSScriptRoot '..\bridge-host\CodexBridgeHost.csproj'
$project = [IO.Path]::GetFullPath($project)
$executable = Join-Path (Split-Path $project) 'bin\Release\net8.0-windows\CodexBridgeHost.exe'

if (-not (Test-Path -LiteralPath $executable)) {
    & (Join-Path $PSScriptRoot 'build-bridge-host.ps1')
}

Start-Process -FilePath $executable
