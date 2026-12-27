# Use a normal ride. --exit-after-* and scripted checks bypass player saves.
param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][string]$CaseDirectory,
    [switch]$VerifyRestore
)
$ErrorActionPreference = 'Stop'
if ($VerifyRestore) {
    Add-Type -TypeDefinition @"
using System;
using System.Runtime.InteropServices;
public static class RideTestWindow {
    [DllImport("user32.dll")] public static extern bool ShowWindowAsync(IntPtr window, int command);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr window);
}
"@
}
$exe = (Resolve-Path -LiteralPath $Executable).Path
$root = (New-Item -ItemType Directory -Path $CaseDirectory).FullName
$cases = [ordered]@{
    fresh = $null
    legacy = '{"lastMap":"whut","touchSwapped":true}'
    truncated = '{"schema":"forzero-profile-v1","lastMap":'
    unknown = '{"schema":"forzero-profile-v9","lastMap":"whut"}' + "`n"
    unrelated = '{"notes":"test"}'
}
foreach ($name in $cases.Keys) {
    $folder = (New-Item -ItemType Directory -Path (Join-Path $root $name)).FullName
    $file = Join-Path $folder 'profile.json'
    if ($null -ne $cases[$name]) {
        [IO.File]::WriteAllText($file, $cases[$name], [Text.UTF8Encoding]::new($false))
        $original = (Get-FileHash -LiteralPath $file).Hash
        $modified = (Get-Item -LiteralPath $file).LastWriteTimeUtc
    }
    $arguments = @('--no-audio', '--width=800', '--height=480', ('"--save-dir=' + $folder.Replace('\','/') + '"'))
    $client = Start-Process -FilePath $exe -WindowStyle Hidden -PassThru -ArgumentList $arguments `
        -RedirectStandardOutput "$folder/client.log" -RedirectStandardError "$folder/client.err"
    $null = $client.Handle
    try {
        $timer = [Diagnostics.Stopwatch]::StartNew()
        while (!$client.WaitForExit(150)) {
            $client.Refresh()
            if ($client.MainWindowTitle -match '^FORZERO 2\s+\S+\s+\d+ FPS$') { break }
            if ($timer.Elapsed.TotalSeconds -gt 30) { throw "No rendered frame in $folder" }
        }
        if ($VerifyRestore -and $name -eq 'fresh') {
            $window = $client.MainWindowHandle
            if ($window -eq [IntPtr]::Zero) { throw "Test client has no window" }
            foreach ($command in 6,9) {
                if (![RideTestWindow]::ShowWindowAsync($window,$command)) { throw "Window state request failed" }
                $wait = [Diagnostics.Stopwatch]::StartNew()
                while ([RideTestWindow]::IsIconic($window) -ne ($command -eq 6)) {
                    if ($client.HasExited -or $wait.Elapsed.TotalSeconds -gt 5) { throw "Window transition failed" }
                    Start-Sleep -Milliseconds 50
                }
                Start-Sleep -Milliseconds 350
            }
            $client.Refresh()
            if ($client.HasExited -or !$client.Responding) { throw "Unresponsive on restore" }
            Write-Output "[PASS] Client window minimized and restored"
        }
        if ($client.HasExited -or !$client.CloseMainWindow() -or !$client.WaitForExit(15000) -or $client.ExitCode -ne 0) {
            throw "Normal window close failed in $folder"
        }
    } finally {
        if (!$client.HasExited) { $client.Kill(); $client.WaitForExit() }
        $client.Dispose()
    }
    if ($name -in 'fresh','legacy') {
        $saved = Get-Content -LiteralPath $file -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($saved.schema -ne 'forzero-profile-v1' -or
            ($name -eq 'legacy' -and (!$saved.touchSwapped -or $saved.lastMap -ne 'whut'))) {
            throw "New or migrated profile invalid in $folder"
        }
    } elseif ((Get-FileHash -LiteralPath $file).Hash -ne $original -or
              (Get-Item -LiteralPath $file).LastWriteTimeUtc -ne $modified -or (Test-Path -LiteralPath "$file.tmp")) {
        throw "Protected profile changed in $folder"
    }
    Write-Output "[PASS] Normal window close, $name"
}
