param(
    [int]$Width = 1024,
    [int]$Height = 640,
    [switch]$IsolatedBinary
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$exe = Join-Path $root 'build/FORZERO 2.exe'
$case = 'build/friends-' + [Guid]::NewGuid().ToString('N')
$out = Join-Path $root $case
New-Item -ItemType Directory -Path $out | Out-Null
Write-Host "Captures and logs in $out"
if ($IsolatedBinary) {
    Copy-Item -LiteralPath $exe -Destination "$out/friends.exe"
    Get-ChildItem -LiteralPath (Join-Path $root 'build') -Filter '*.dll' | Copy-Item -Destination $out
    $exe = "$out/friends.exe"
}

# The guest waits for the host invitation. Each role is a real game process
# with separate temporary saves and no access to the desktop clipboard.
$jobs = @{}
try {
    foreach ($role in 'host','guest') {
        $arguments = @("--verify-$role","--capture-dir=$case","--save-dir=$case/$role",
                       '--map=bloomsbury',"--width=$Width","--height=$Height",'--no-audio')
        $jobs[$role] = Start-Process -FilePath $exe -WorkingDirectory $root -WindowStyle Hidden -PassThru `
            -ArgumentList $arguments -RedirectStandardOutput "$out/$role.log" -RedirectStandardError "$out/$role.err"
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
} finally {
    foreach ($process in $jobs.Values) {
        if (!$process.HasExited) { Stop-Process -InputObject $process }
    }
}
