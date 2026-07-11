#!/bin/bash
# X-bridge EXIT dip smoke-harness. Pre-kill, run launcher, sleep, dump logs.
# Do NOT call set -e: we want individual command failures to print + continue.

cd /c/Users/pi/game

echo "=== Pre-kill any old xg2.exe ==="
taskkill //F //IM xg2.exe 2>&1 | head -3 || true
sleep 2

echo "=== Confirm launcher's AUTOPRESS-remove line is in place ==="
grep -E 'Remove-Item Env:.XG2_AUTOPRESS' _smoke_launch.ps1

echo "=== Launch xg2.exe via corrected launcher ==="
powershell -NoProfile -ExecutionPolicy Bypass -File _smoke_launch.ps1

echo "=== Sleeping 180s: boot(~30s) + race fly-around + user drives X-bridge ==="
sleep 180

echo
echo "=== Process alive check ==="
powershell -NoProfile -Command 'Get-Process xg2 -EA SilentlyContinue | Select-Object Id,StartTime,@{N="Elapsed";E={[int]((Get-Date) - $_.StartTime).TotalSeconds}} | Format-Table -AutoSize'

echo
echo "=== Log file sizes ==="
ls -la xg2_smoke.log xg2_smoke.err

echo
echo "=== ALL [camanchor] anchors from THIS run (8 max) ==="
grep '\[camanchor\]' xg2_smoke.log

echo
echo "=== Reason distribution ==="
grep -oE '\[camanchor\] (dist|edge|rail|rail\+far|rail\+edge)' xg2_smoke.log | sort | uniq -c

echo
echo "=== Phase / racing markers (look for phase=0 + ID5_RENDER cycles) ==="
grep -E 'phase=0|ID5_RENDER|cammode|racegate|racer0|GFX=|vi-rate' xg2_smoke.log | head -30

echo
echo "=== Tail (last 40 lines: current game state) ==="
tail -40 xg2_smoke.log

echo
echo "=== Stderr head ==="
head -30 xg2_smoke.err
