# Smoke-test launcher for xg2.exe with XG2_CAMANCHOR=1.
# - kills any running xg2.exe first
# - launches with env vars XG2_CAMANCHOR=1, XG2_AUTOPRESS=1, XG2_AUTONAV=1
# - redirects stdout to xg2_smoke.log and stderr to xg2_smoke.err
# - retries once if the first launch dies (Vulkan init transient)
# - prints PID + any early-exit code to its own stdout (captured by bash)

Get-Process xg2 -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
Start-Sleep -Seconds 2

$env:XG2_CAMANCHOR  = '1'
Remove-Item Env:XG2_CAMANCHOR2 -ErrorAction SilentlyContinue  # DISABLED for A/B test
# XG2_AUTOPRESS DISABLED — was auto-pinning the main menu to item 0 and
# suppressing in-race START. With it on the bike never drives (player
# has no real input). Per user 2026-07-08: keep OFF so manual driving
# can verify the X-bridge EXIT dip / capture the [camanchor] rail firings.
# NOTE: setting $env:VAR='' would NOT disable it (getenv('') returns a
# non-null pointer); we must REMOVE the env var so getenv() == nullptr.
Remove-Item Env:\XG2_AUTOPRESS -ErrorAction SilentlyContinue
$env:XG2_AUTONAV    = '1'

$exe    = 'C:\Users\pi\game\xg2.exe'
$stdout = 'C:\Users\pi\game\xg2_smoke.log'
$stderr = 'C:\Users\pi\game\xg2_smoke.err'

if (Test-Path $stdout) { Remove-Item $stdout -Force }
if (Test-Path $stderr) { Remove-Item $stderr -Force }

$proc = Start-Process -FilePath $exe `
    -RedirectStandardOutput $stdout `
    -RedirectStandardError  $stderr `
    -PassThru
Write-Host ("PID={0}" -f $proc.Id)

Start-Sleep -Seconds 4
if ($proc.HasExited) {
    Write-Host ("EARLYEXIT code={0} - retrying once" -f $proc.ExitCode)
    $proc = Start-Process -FilePath $exe `
        -RedirectStandardOutput $stdout `
        -RedirectStandardError  $stderr `
        -PassThru
    Write-Host ("RETRY_PID={0}" -f $proc.Id)
    Start-Sleep -Seconds 4
    if ($proc.HasExited) {
        Write-Host ("RETRY_EARLYEXIT code={0}" -f $proc.ExitCode)
    } else {
        Write-Host ("RETRY_ALIVE PID={0}" -f $proc.Id)
    }
} else {
    Write-Host ("ALIVE after 4s PID={0}" -f $proc.Id)
}
