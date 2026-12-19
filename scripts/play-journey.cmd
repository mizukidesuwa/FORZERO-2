@echo off
setlocal
cd /d "%~dp0.." || exit /b 1
if not exist "build\FORZERO 2.exe" goto missing
set "demo=build\journey-play"
if not exist "%demo%\stories\" mkdir "%demo%\stories" || goto missing
if not exist "%demo%\stories\morning-ride.json" (
    copy /-Y "tools\story\example.json" "%demo%\stories\morning-ride.json" >nul || goto missing
)
"build\FORZERO 2.exe" --map=whut --save-dir=build/journey-play %*
exit /b %errorlevel%

:missing
echo Build FORZERO 2 and prepare WHUT first. See plans\REWORK.md.
pause
exit /b 1
