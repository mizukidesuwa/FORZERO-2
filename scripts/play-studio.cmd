@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist "build\FORZERO 2.exe" goto missing
if not exist "assets\maps\bloomsbury\workshop.json" goto missing
if not exist "assets\garage\classic.fzms" (
    node tools/garage/export.mjs
    if errorlevel 1 goto missing
)
set "save=build/studio-play"
if /i "%~1"=="guest" set "save=build/studio-guest"
"build\FORZERO 2.exe" --map=bloomsbury --try-bedford --save-dir=%save%
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and export London and garage assets first. See plans\REWORK.md.
pause
exit /b 1
