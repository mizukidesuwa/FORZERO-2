@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist "build\FORZERO 2.exe" goto missing
if not exist "assets\maps\bloomsbury\workshop.json" goto missing
if not exist "assets\maps\whut\world.fzwq" goto missing
start "FORZERO 2 Guest" "build\FORZERO 2.exe" --map=whut --width=1024 --height=640 --save-dir=build/friends-guest %*
if errorlevel 1 exit /b 1
"build\FORZERO 2.exe" --map=bloomsbury --try-bedford --width=1024 --height=640 --save-dir=build/friends-host %*
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and prepare London and WHUT assets first. See plans\REWORK.md.
pause
exit /b 1
