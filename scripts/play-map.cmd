@echo off
setlocal
set "map=%~f1"
cd /d "%~dp0.." || exit /b 1
set "FORZERO_ROOT=%CD%"
if not defined map set "map=tools\map-kit\scripts\fixtures\cycle-crossing-ugc.json"
node tools\map-kit\scripts\ride.mjs "%map%"
if errorlevel 1 (
    echo Map preview failed. Check the message above.
    pause
    exit /b 1
)
