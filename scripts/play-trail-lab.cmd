@echo off
setlocal
if exist "%~dp0FORZERO 2.exe" (
    cd /d "%~dp0" || exit /b 1
    set "FORZERO_BUILD=."
) else (
    cd /d "%~dp0.." || exit /b 1
    if not defined FORZERO_BUILD set "FORZERO_BUILD=build"
)
if not exist "%FORZERO_BUILD%\FORZERO 2.exe" goto missing
if not exist "assets\maps\bloomsbury\world.fzwq" goto missing
if not exist "assets\vehicles\trail.fzmesh" goto missing
"%FORZERO_BUILD%\FORZERO 2.exe" --shader-dir="%FORZERO_BUILD%\shaders" --map=bloomsbury --vehicle=trail --try-bedford --try-assembly --save-dir=build/trail-lab-play %*
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and prepare the London and motorcycle assets first. See docs\TRAIL_WORKSHOP.md.
pause
exit /b 1
