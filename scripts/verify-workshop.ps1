param(
    [string]$BuildDir = "build",
    [int]$Width = 1280,
    [int]$Height = 720,
    [switch]$Fullscreen,
    [ValidateSet('bloomsbury','gdut','shunde2','whut','yuehai','zzu','all')]
    [string]$Map = 'bloomsbury'
)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $tag = if ($Fullscreen) { 'fullscreen' } else { "$($Width)x$Height" }
    $app = Join-Path $BuildDir 'FORZERO 2.exe'
    $maps = if ($Map -eq 'all') { 'bloomsbury','gdut','shunde2','whut','yuehai','zzu' } else { $Map }
    foreach ($campus in $maps) {
        $dir = Join-Path $BuildDir "verify-workshop-$tag"
        if ($campus -ne 'bloomsbury') { $dir = Join-Path $dir $campus }
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
        $options = @('--no-audio', "--width=$Width", "--height=$Height", "--map=$campus", "--save-dir=$dir")
        if ($Fullscreen) { $options += '--fullscreen' }
        & $app @options --verify-workshop "--capture-dir=$dir" *> "$dir/ride.log"
        if ($LASTEXITCODE -ne 0 -or !(Select-String -Path "$dir/ride.log" -SimpleMatch "map=$campus ")) {
            Get-Content "$dir/ride.log" -Tail 6
            throw "Workshop ride failed on $campus"
        }
        $line = Select-String -Path "$dir/ride.log" -Pattern 'Save root (.+)'
        if (-not $line) { throw 'Workshop verification did not report a completed ride' }
        Write-Output $line.Line
        $save = $line.Matches[0].Groups[1].Value.Trim()
        & $app @options "--verify-workshop-reopen=$save" "--capture-dir=$dir/reopened" *> "$dir/reopen.log"
        if ($LASTEXITCODE -ne 0 -or !(Select-String -Path "$dir/reopen.log" -SimpleMatch "map=$campus ")) {
            Get-Content "$dir/reopen.log" -Tail 6
            throw "Fresh-process profile check failed on $campus"
        }
        Get-Content "$dir/reopen.log" -First 1
    }
} finally {
    Pop-Location
}
