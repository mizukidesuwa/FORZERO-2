param(
    [ValidateSet('Release', 'Debug')]
    [string]$Config = 'Release',
    [switch]$LocalGcc,
    [ValidateRange(1, 128)] [int]$Jobs = 8,
    [switch]$Clean,
    [switch]$RequireGame
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$buildDir = Join-Path $root 'build'

# Use the generator's clean target to preserve test fixtures and local rides.
$buildArgs = @('--parallel', "$Jobs")
if ($Clean) { $buildArgs += '--clean-first' }

$sw = [System.Diagnostics.Stopwatch]::StartNew()

$cmake = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmake) {
    $ninja = Get-Command ninja -ErrorAction SilentlyContinue
    $genArgs = if ($ninja) { @('-G', 'Ninja') } else { @() }
    # Some Windows hosts exclude PATH from the DLL search for GCC subprocesses.
    if ($LocalGcc) {
        $bin = Split-Path -Parent (Get-Command g++ -CommandType Application -ErrorAction Stop).Source
        $cc = & (Join-Path $bin 'g++.exe') '-print-prog-name=cc1plus'
        $local = Join-Path $buildDir 'local-gcc'
        New-Item -ItemType Directory -Force -Path $local | Out-Null
        $runtime = 'libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll','libiconv-2.dll','SDL3.dll'
        foreach ($file in $runtime) {
            Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $buildDir
        }
        foreach ($file in 'cc1.exe','cc1plus.exe','collect2.exe','liblto_plugin.dll') {
            Copy-Item -LiteralPath (Join-Path (Split-Path -Parent $cc) $file) -Destination $local
        }
        foreach ($file in 'as.exe','ld.exe','libgcc_s_seh-1.dll','libstdc++-6.dll','libwinpthread-1.dll',
                           'libiconv-2.dll','libgmp-10.dll','libisl-23.dll','libmpc-3.dll','libmpfr-6.dll',
                           'libintl-8.dll','libzstd.dll','zlib1.dll') {
            Copy-Item -LiteralPath (Join-Path $bin $file) -Destination $local
        }
        $prefix = $local.Replace('\','/')
        $genArgs += "-DCMAKE_CXX_FLAGS=-B$prefix/","-DCMAKE_C_FLAGS=-B$prefix/"
        # windres launches its own GCC preprocessor for the Windows icon and version.
        $genArgs += "-DCMAKE_RC_FLAGS=--preprocessor-arg=-B$prefix/"
    }
    if ($RequireGame) {
        $genArgs += '-DFORZERO_REQUIRE_GAME=ON'
    }
    Write-Host "[build] Using CMake ($($cmake.Source))$(if ($ninja) { ' + Ninja' }) [$Config]"
    & $cmake.Source -S $root -B $buildDir @genArgs "-DCMAKE_BUILD_TYPE=$Config" '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON'
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $cmake.Source --build $buildDir --config $Config @buildArgs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $sw.Stop()
    Write-Host ("[build] Done in {0:F2}s" -f $sw.Elapsed.TotalSeconds)
    exit 0
}

$gppCmd = Get-Command g++ -ErrorAction SilentlyContinue
$gpp = if ($gppCmd) { $gppCmd.Source } elseif (Test-Path 'D:\MSYS2\ucrt64\bin\g++.exe') { 'D:\MSYS2\ucrt64\bin\g++.exe' } else { $null }
if (-not $gpp) {
    Write-Error 'Neither cmake nor g++ was found. Install CMake or MSYS2 UCRT64 g++.'
    exit 1
}

$objDir = Join-Path $buildDir 'obj'
New-Item -ItemType Directory -Force -Path $objDir | Out-Null

$sources = @(
    'src/core/json.cpp',
    'src/sim/params.cpp',
    'src/sim/control_state.cpp',
    'src/sim/terrain_contact.cpp',
    'src/sim/wheel_contact.cpp',
    'src/sim/dynamics.cpp',
    'src/sim/rider.cpp',
    'src/race/ride_step.cpp',
    'src/world/map_world_query.cpp',
    'src/race/rivals.cpp',
    'src/race/time_trial.cpp',
    'src/race/exploration.cpp',
    'src/race/workshop_network.cpp',
    'src/sim/bike_build.cpp',
    'src/world/traffic.cpp',
    'src/world/traffic_flow.cpp',
    'src/world/traffic_contact.cpp',
    'src/tools/replay_main.cpp'
)

$optFlags = if ($Config -eq 'Release') { @('-O2') } else { @('-O0', '-g') }
$commonFlags = @('-std=c++20', '-Wall', '-Wextra', '-Wpedantic', "-I$($root)\src") + $optFlags

$ver = (& $gpp --version | Select-Object -First 1)
Write-Host "[build] Using $ver [$Config]"

$objects = @()
foreach ($rel in $sources) {
    $srcPath = Join-Path $root $rel
    $objName = ($rel -replace '[/\\]', '_') + '.o'
    $objPath = Join-Path $objDir $objName
    $objects += $objPath
    & $gpp @commonFlags -c $srcPath -o $objPath
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$outExe = Join-Path $buildDir 'forzero_replay.exe'
& $gpp @commonFlags @objects -o $outExe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$sw.Stop()
Write-Host ("[build] Built {0} in {1:F2}s" -f $outExe, $sw.Elapsed.TotalSeconds)
