@echo off
setlocal
set "map=%~f1"
cd /d "%~dp0.." || exit /b 1
set "FORZERO_ROOT=%CD%"
if not defined map set "map=tools\map-kit\scripts\fixtures\cycle-crossing-ugc.json"
rem A v3 preview needs the original declaration, which is absent from a mesh/world pair.
node --input-type=module -e "import fs from 'node:fs'; import {mapAuthoringLimits as limits,trafficMapPackageVersion as v} from './tools/map-kit/src/data/map-authoring.js'; const p=process.argv[1]; if(fs.statSync(p).size<=limits.bytes+3 && JSON.parse(fs.readFileSync(p,'utf8').replace(/^\uFEFF/,'')).schemaVersion===v)process.exit(3)" "%map%"
if "%errorlevel%"=="3" (
    "build\FORZERO 2.exe" "--preview-map=%map%"
) else (
    node tools\map-kit\scripts\ride.mjs "%map%"
)
if errorlevel 1 (
    echo Map preview failed. Check the message above.
    pause
    exit /b 1
)
