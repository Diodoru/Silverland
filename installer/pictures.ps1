# Draws the icon of the application and the two pictures of the installer, from those of the interface.
# To be run again when plugin\assets\cab.jpg or amp-on.jpg changes.
Add-Type -AssemblyName System.Drawing
$root = Split-Path -Parent $PSScriptRoot
function New-Canvas([int]$w, [int]$h) { $b = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb); $g = [System.Drawing.Graphics]::FromImage($b); $g.SmoothingMode = 'AntiAlias'; $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; return $b, $g }
function Rounded([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) { $p = New-Object System.Drawing.Drawing2D.GraphicsPath; $d = 2 * $r; $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90); $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90); $p.CloseFigure(); return $p }
# --- the icon: the head of the header, on the walnut wall
$cab = [System.Drawing.Image]::FromFile("$root\plugin\assets\cab.jpg")
$n = 512; $b, $g = New-Canvas $n $n
$shape = Rounded 16 16 480 480 96
$g.SetClip($shape); $g.DrawImage($cab, (New-Object System.Drawing.Rectangle 0, 0, $n, $n), 0, 300, 560, 560, 'Pixel')
$g.FillRectangle((New-Object System.Drawing.SolidBrush ([System.Drawing.Color]::FromArgb(120, 20, 12, 8))), 0, 0, $n, $n); $g.ResetClip()
$k = 12.2; $cx = 256; $cy = 262
function X($v) { [single]($cx + $k * $v) }; function Y($v) { [single]($cy + $k * $v) }
foreach ($layer in @(@(0, 10, 110), @(0, 0, 255))) {
  $dy = $layer[1]; $path = New-Object System.Drawing.Drawing2D.GraphicsPath; $path.FillMode = 'Alternate'
  $path.AddPath((Rounded (X -16) ((Y -8.5) + $dy) ($k * 32) ($k * 20) ($k * 2.2)), $false)
  $path.AddRectangle((New-Object System.Drawing.RectangleF (X -13.4), ((Y 0.6) + $dy), ($k * 26.8), ($k * 1.5)))
  foreach ($i in 0..4) { $r = 1.55 * $k; $path.AddEllipse([single]((X (-10.8 + 5.4 * $i)) - $r), [single]((Y -4.0) - $r + $dy), [single](2 * $r), [single](2 * $r)) }
  $color = if ($dy) { [System.Drawing.Color]::FromArgb(110, 0, 0, 0) } else { [System.Drawing.Color]::FromArgb(255, 240, 236, 228) }
  $g.FillPath((New-Object System.Drawing.SolidBrush $color), $path)
  $pen = New-Object System.Drawing.Pen $color, ([single]($k * 1.7)); $pen.StartCap = 'Round'; $pen.EndCap = 'Round'
  $g.DrawArc($pen, (X -7.2), [single]((Y -11.9) + $dy), [single]($k * 14.4), [single]($k * 9), 200, 140)
}
$b.Save("$root\plugin\assets\icon.png"); $g.Dispose()
# --- the last page of the installer: a slice of the amplifier
$amp = [System.Drawing.Image]::FromFile("$root\plugin\assets\amp-on.jpg")
$w, $g = New-Canvas 480 918; $g.DrawImage($amp, (New-Object System.Drawing.Rectangle 0, 0, 480, 918), 745, 0, 753, 1440, 'Pixel'); $w.Save("$root\installer\image.png"); $g.Dispose()
$s, $g = New-Canvas 174 174; $g.DrawImage($b, 0, 0, 174, 174); $s.Save("$root\installer\small.png"); $g.Dispose()
