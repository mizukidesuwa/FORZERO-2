param(
    [string]$BuildDir = "build",
    [int]$Width = 1280,
    [int]$Height = 720,
    [switch]$Fullscreen
)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $tag = if ($Fullscreen) { 'fullscreen' } else { "$($Width)x$Height" }
    $dir = "build/verify-workshop-$tag"
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $app = Join-Path $BuildDir 'FORZERO 2.exe'
    $options = @('--no-audio', "--width=$Width", "--height=$Height")
    if ($Fullscreen) { $options += '--fullscreen' }
    & $app @options --verify-workshop "--capture-dir=$dir" *> "$dir/ride.log"
    if ($LASTEXITCODE -ne 0) {
        Get-Content "$dir/ride.log" -Tail 6
        throw 'Workshop ride failed'
    }
    $line = Select-String -Path "$dir/ride.log" -Pattern 'Save root (.+)'
    if (-not $line) { throw 'Workshop verification did not report a completed ride' }
    Write-Output $line.Line
    $save = $line.Matches[0].Groups[1].Value.Trim()
    & $app @options "--verify-workshop-reopen=$save" "--capture-dir=$dir/reopened" *> "$dir/reopen.log"
    if ($LASTEXITCODE -ne 0) {
        Get-Content "$dir/reopen.log" -Tail 6
        throw 'Fresh-process profile check failed'
    }
    Get-Content "$dir/reopen.log" -First 1
} finally {
    Pop-Location
}
