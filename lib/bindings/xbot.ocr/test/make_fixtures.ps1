param([Parameter(Mandatory = $true)][string]$Directory)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$bitmap = [Drawing.Bitmap]::new(800, 200)
$graphics = [Drawing.Graphics]::FromImage($bitmap)
$font = [Drawing.Font]::new('Arial', 76, [Drawing.FontStyle]::Bold, [Drawing.GraphicsUnit]::Pixel)
try {
    $graphics.Clear([Drawing.Color]::White)
    $bitmap.Save((Join-Path $Directory 'blank.png'), [Drawing.Imaging.ImageFormat]::Png)
    $graphics.DrawString('HELLO 123', $font, [Drawing.Brushes]::Black, 28, 48)
    $bitmap.Save((Join-Path $Directory 'hello.png'), [Drawing.Imaging.ImageFormat]::Png)
} finally {
    $font.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
}
