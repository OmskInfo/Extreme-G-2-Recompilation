@echo off
REM Launch the XG2 recomp from the game dir (it loads xg2.z64 + extracted/ via relative paths).
cd /d C:\Users\pi\game
echo Launching OpenXG2... a game window will open shortly (title bar shows FPS).
echo.
echo Controls: Enter/Space = START   X = A   Z = B   Shift = Z   arrows = D-pad   WASD = stick   Q/E = L/R
echo (Click the game window so it has focus before pressing keys.)
echo Note: ~1 in 3 launches can fail during graphics init - just run this again.
echo.
REM Redirect output to a log so console I/O doesn't slow the game.
xg2.exe > run.log 2>&1
echo (game exited - see run.log) - press a key to close
pause >nul
