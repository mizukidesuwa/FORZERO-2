@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist "build\FORZERO 2.exe" goto missing
if not exist "assets\maps\bloomsbury\world.fzwq" goto missing
if not exist "assets\garage\classic.fzms" goto missing
"build\FORZERO 2.exe" --map=bloomsbury --vehicle=bike --try-bedford --try-bike-lab --save-dir=build/bike-lab-play %*
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and prepare London and garage assets first. See plans\REWORK.md.
pause
exit /b 1
