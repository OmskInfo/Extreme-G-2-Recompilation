param(
    [int]$Port = 8787
)

$ErrorActionPreference = 'Stop'
$tailscale = Get-Command tailscale -ErrorAction SilentlyContinue
if (-not $tailscale) {
    throw 'Tailscale is not installed or is not on PATH. Install it on both the PC and phone first.'
}

Write-Host "Publishing localhost:$Port privately through Tailscale Serve..." -ForegroundColor Cyan
& $tailscale.Source serve --bg "http://127.0.0.1:$Port"
if ($LASTEXITCODE -ne 0) {
    throw "Tailscale Serve failed with exit code $LASTEXITCODE. Run 'tailscale serve --help' to inspect the installed version."
}
& $tailscale.Source serve status
