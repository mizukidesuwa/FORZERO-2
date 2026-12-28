param(
    [int]$Width = 1024,
    [int]$Height = 640,
    [string]$BuildDirectory = 'build',
    [switch]$Chase,
    [switch]$Custom,
    [switch]$District,
    [switch]$SameMap,
    [switch]$Cruise,
    [switch]$SharedMap,
    [switch]$LargeMap,
    [switch]$Speed,
    [switch]$IsolatedBinary,
    [switch]$Visible,
    [string]$CaseDirectory
)
$ErrorActionPreference = 'Stop'
if ($LargeMap) { $SharedMap = $true }
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$binary = Join-Path $root $BuildDirectory
$exe = Join-Path $binary 'FORZERO 2.exe'
$case = if ($CaseDirectory) { $CaseDirectory } else { "$BuildDirectory/checks/friends-" + [Guid]::NewGuid().ToString('N') }
$out = Join-Path $root $case
New-Item -ItemType Directory -Path $out | Out-Null
if ($Cruise) {
    if ($Custom -or $District -or $Chase -or $Speed) { throw 'Use -Cruise separately from race cases.' }
    Set-Content -LiteralPath "$out/scenario.txt" -Value 'cruise' -Encoding ascii
}
if ($Chase) { Set-Content -LiteralPath "$out/scenario.txt" -Value 'chase' -Encoding ascii }
if ($District) {
    if ($Chase -or $Custom) { throw 'Use -District on its own.' }
    Set-Content -LiteralPath "$out/scenario.txt" -Value 'district' -Encoding ascii
}
if ($Custom) {
    if ($Chase) { throw 'Use -Custom for races or -Chase for tag.' }
    Set-Content -LiteralPath "$out/scenario.txt" -Value 'custom' -Encoding ascii
}
if ($SharedMap) {
    if ($Chase -or $Custom -or $District -or $SameMap) { throw 'Use -SharedMap on its own.' }
    Set-Content -LiteralPath "$out/scenario.txt" -Value 'map' -Encoding ascii
    if ($LargeMap) {
        node "$root/tools/map-kit/scripts/verify-capacity.mjs" --room-fixture "$out/room-map.json"
        if ($LASTEXITCODE -ne 0) { throw 'Large room map generation failed.' }
    } else {
        Copy-Item -LiteralPath "$root/tools/map-kit/scripts/fixtures/cycle-crossing-ugc.json" -Destination "$out/room-map.json"
    }
}
if ($Speed) {
    if ($Chase -or $District) { throw 'Speed is only available for racing.' }
    $scenario = if ($SharedMap) { 'speed-map' } else { 'speed' }
    Set-Content -LiteralPath "$out/scenario.txt" -Value $scenario -Encoding ascii
}
if (!$SameMap) { Set-Content -LiteralPath "$out/cross-map.txt" -Value 'whut' -Encoding ascii }
Write-Host "Captures and logs in $out"
if ($IsolatedBinary) {
    Copy-Item -LiteralPath $exe -Destination "$out/friends.exe"
    Get-ChildItem -LiteralPath $binary -Filter '*.dll' | Copy-Item -Destination $out
    $exe = "$out/friends.exe"
}

# The guest waits for the host invitation. Each role is a real game process
# with separate temporary saves and no access to the desktop clipboard.
$jobs = @{}
try {
    foreach ($role in 'host','guest') {
        $map = if ($role -eq 'guest' -and !$SameMap) { 'whut' } else { 'bloomsbury' }
        $arguments = @("--verify-$role","--capture-dir=$case","--save-dir=$case/$role",
                       "--map=$map","--width=$Width","--height=$Height",'--no-audio')
        $arguments += if ($Visible) { '--visible' } else { '--headless' }
        $jobs[$role] = Start-Process -FilePath $exe -WorkingDirectory $root -WindowStyle Hidden -PassThru `
            -ArgumentList $arguments -RedirectStandardOutput "$out/$role.log" -RedirectStandardError "$out/$role.err"
        $null = $jobs[$role].Handle
    }
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while ($jobs.Count) {
        if ($timer.Elapsed.TotalSeconds -gt 160) { throw "Timed out. See $out" }
        foreach ($role in @($jobs.Keys)) {
            $process = $jobs[$role]
            if (!$process.HasExited) { continue }
            $process.WaitForExit()
            $jobs.Remove($role)
            if ($process.ExitCode -ne 0 -or !(Select-String -LiteralPath "$out/$role.log" -SimpleMatch "[PASS] $role" -Quiet)) {
                Get-Content -LiteralPath "$out/$role.err" -Tail 15
                throw "$role failed. See $out"
            }
            Get-Content -LiteralPath "$out/$role.log" -Tail 8
        }
        Start-Sleep -Milliseconds 250
    }
    if ($Cruise) {
        if ((Get-FileHash -LiteralPath "$out/host-routes.txt").Hash -ne (Get-FileHash -LiteralPath "$out/guest-routes.txt").Hash) {
            throw "Different vehicles or routes. See $out"
        }
        Write-Host '[PASS] Matching vehicle layouts, route geometry and work-site assignments'
    }
} finally {
    foreach ($process in $jobs.Values) {
        if (!$process.HasExited) { Stop-Process -InputObject $process }
    }
}
