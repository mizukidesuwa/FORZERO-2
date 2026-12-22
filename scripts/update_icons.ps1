# Rebuild the desktop and Apple icon assets from the same vector as the APK.
# Run on Windows with pwsh -STA. Normal builds consume the packaged assets.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName PresentationCore,WindowsBase
$platform = Join-Path (Split-Path -Parent $PSScriptRoot) 'platform'
[xml]$icon = Get-Content -LiteralPath (Join-Path $platform 'android/res/drawable/ride_icon.xml') -Raw
$android = 'http://schemas.android.com/apk/res/android'
$vector = $icon.DocumentElement
$windows = Join-Path $platform 'windows'
$catalog = Join-Path $platform 'ios/Icons.xcassets/AppIcon.appiconset'
New-Item -ItemType Directory -Force -Path $windows,$catalog | Out-Null

function ConvertTo-RideIconPng([int]$Size) {
    $visual = [Windows.Media.DrawingVisual]::new()
    $context = $visual.RenderOpen()
    $context.PushTransform([Windows.Media.ScaleTransform]::new(
        $Size / [double]$vector.GetAttribute('viewportWidth',$android),
        $Size / [double]$vector.GetAttribute('viewportHeight',$android)))
    foreach ($path in $vector.SelectNodes('path')) {
        $geometry = [Windows.Media.Geometry]::Parse($path.GetAttribute('pathData',$android))
        $color = [Windows.Media.ColorConverter]::ConvertFromString($path.GetAttribute('fillColor',$android))
        $context.DrawGeometry([Windows.Media.SolidColorBrush]::new($color),$null,$geometry)
    }
    $context.Pop()
    $context.Close()
    $image = [Windows.Media.Imaging.RenderTargetBitmap]::new($Size,$Size,96,96,[Windows.Media.PixelFormats]::Pbgra32)
    $image.Render($visual)
    $rgb = [Windows.Media.Imaging.FormatConvertedBitmap]::new($image,[Windows.Media.PixelFormats]::Rgb24,$null,0)
    $encoder = [Windows.Media.Imaging.PngBitmapEncoder]::new()
    $encoder.Frames.Add([Windows.Media.Imaging.BitmapFrame]::Create($rgb))
    $buffer = [IO.MemoryStream]::new()
    try {
        $encoder.Save($buffer)
        return ,$buffer.ToArray()
    } finally { $buffer.Dispose() }
}

[IO.File]::WriteAllBytes((Join-Path $catalog 'Ride.png'),(ConvertTo-RideIconPng 1024))
$sizes = 16,24,32,48,64,128,256
$blocks = foreach ($size in $sizes) { ,(ConvertTo-RideIconPng $size) }
$data = [IO.MemoryStream]::new()
$ico = [IO.BinaryWriter]::new($data)
try {
    $ico.Write([uint16]0)
    $ico.Write([uint16]1)
    $ico.Write([uint16]$sizes.Count)
    $offset = 6 + 16 * $sizes.Count
    for ($i=0; $i -lt $sizes.Count; ++$i) {
        $pixel = [byte]($sizes[$i] % 256)
        $ico.Write([byte[]]@($pixel,$pixel,0,0))
        $ico.Write([uint16]1)
        $ico.Write([uint16]24)
        $ico.Write([uint32]$blocks[$i].Length)
        $ico.Write([uint32]$offset)
        $offset += $blocks[$i].Length
    }
    foreach ($block in $blocks) { $ico.Write([byte[]]$block) }
    $ico.Flush()
    [IO.File]::WriteAllBytes((Join-Path $windows 'ride.ico'),$data.ToArray())
} finally { $ico.Dispose() }
