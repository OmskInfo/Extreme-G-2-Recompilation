@echo off
cd /d C:\Users\pi\game
echo === CAMCLAMP TEST RUN %DATE% %TIME% === > camclamp_test.log
set XG2_CAMCLAMP=1
set XG2_AUTOPRESS=1
echo Running with XG2_CAMCLAMP=1 XG2_AUTOPRESS=1...
echo (Close the game window to stop the test, or press Alt+F4)
echo.
app\build\xg2.exe >> camclamp_test.log 2>&1
echo === RUN COMPLETE === >> camclamp_test.log
echo.
echo Test complete. Check camclamp_test.log for [camclamp] output.
echo.
findstr /c:"[camclamp]" camclamp_test.log
if errorlevel 1 (
    echo.
    echo *** No [camclamp] fires detected. The clamp never triggered.
    echo     Possible: camera didn't dip, or the race didn't reach the X-bridge.
) else (
    echo.
    echo *** [camclamp] FIRED! See above for clamp details.
)
pause
