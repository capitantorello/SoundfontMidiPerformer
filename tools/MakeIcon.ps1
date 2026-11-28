Add-Type -AssemblyName System.Drawing

$out = Join-Path $PSScriptRoot '..\resources\soundfontmidiperformer.ico'
$out = [System.IO.Path]::GetFullPath($out)
[System.IO.Directory]::CreateDirectory([System.IO.Path]::GetDirectoryName($out)) | Out-Null

$bmp = New-Object System.Drawing.Bitmap(256, 256)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.Clear([System.Drawing.Color]::Transparent)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::HighQuality

$bg = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(34, 45, 64))
$g.FillRectangle($bg, 12, 12, 232, 232)

$border = New-Object System.Drawing.Pen([System.Drawing.Color]::FromArgb(120, 190, 255), 5)
$g.DrawRectangle($border, 14, 14, 228, 228)

$x0 = 42
$y0 = 106
$keyW = 22
$keyH = 100
$white = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(245, 247, 250))
$black = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(18, 22, 30))

for ($i = 0; $i -lt 8; $i++) {
    $x = $x0 + $i * $keyW
    $g.FillRectangle($white, $x, $y0, $keyW - 2, $keyH)
}
foreach ($i in @(0, 1, 3, 4, 5)) {
    $x = $x0 + ($i + 1) * $keyW - 8
    $g.FillRectangle($black, $x, $y0, 16, 62)
}

# Piccola nota musicale sopra la tastiera.
$noteBrush = New-Object System.Drawing.SolidBrush([System.Drawing.Color]::FromArgb(120, 200, 255))
$g.FillEllipse($noteBrush, 118, 60, 26, 18)
$g.FillRectangle($noteBrush, 140, 42, 6, 40)
$g.Dispose()

$sizes = @(16, 32, 48, 64, 128, 256)
$pngs = New-Object System.Collections.ArrayList
foreach ($size in $sizes) {
    $resized = New-Object System.Drawing.Bitmap($size, $size)
    $rg = [System.Drawing.Graphics]::FromImage($resized)
    $rg.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $rg.DrawImage($bmp, 0, 0, $size, $size)
    $rg.Dispose()
    $stream = New-Object System.IO.MemoryStream
    $resized.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    [void]$pngs.Add($stream.ToArray())
    $stream.Dispose()
    $resized.Dispose()
}
$bmp.Dispose()

$ico = New-Object System.IO.MemoryStream
$writer = New-Object System.IO.BinaryWriter($ico)
$writer.Write([uint16]0)
$writer.Write([uint16]1)
$writer.Write([uint16]$pngs.Count)
$offset = 6 + 16 * $pngs.Count
for ($i = 0; $i -lt $pngs.Count; $i++) {
    $size = $sizes[$i]
    $data = $pngs[$i]
    $writer.Write([byte]$(if ($size -eq 256) { 0 } else { $size }))
    $writer.Write([byte]$(if ($size -eq 256) { 0 } else { $size }))
    $writer.Write([byte]0)
    $writer.Write([byte]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]32)
    $writer.Write([int]$data.Length)
    $writer.Write([int]$offset)
    $offset += $data.Length
}
foreach ($data in $pngs) { $writer.Write($data) }
[System.IO.File]::WriteAllBytes($out, $ico.ToArray())
$writer.Dispose()
$ico.Dispose()
Write-Host "Icona creata: $out"
