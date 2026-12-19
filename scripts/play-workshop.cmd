@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist "build\FORZERO 2.exe" goto missing
if not exist "build\route-workshop\play\routes\" (
    "build\forzero_workshop_check.exe" --all --demo
    if errorlevel 1 goto missing
)
"build\FORZERO 2.exe" --map=bloomsbury --save-dir=build/route-workshop/play %*
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and export the workshop maps first. See plans\REWORK.md.
pause
exit /b 1
