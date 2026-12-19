@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist "build\FORZERO 2.exe" goto missing
if not exist "assets\arcade\dila.bin" goto missing
if not exist "assets\maps\whut\world.fzwq" goto missing
"build\FORZERO 2.exe" --map=whut --try-arcade --save-dir=build/arcade-play %*
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and prepare WHUT and arcade assets first. See plans\REWORK.md.
pause
exit /b 1
