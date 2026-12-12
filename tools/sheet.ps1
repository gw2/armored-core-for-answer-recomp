# Puts several screenshots from work\ on one picture (a contact sheet), each
# labelled with its name, so a run of steps can be looked at in one go.
#   tools\sheet.ps1 -Out sheet1 -Names a,b,c,d [-Columns 2] [-Width 860]
param([string]$Out = 'sheet', [string[]]$Names, [int]$Columns = 2, [int]$Width = 860)
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot -Parent
$imgs = @()
foreach ($n in $Names) {
    $p = "$root\work\$n.png"
    if (Test-Path $p) { $imgs += ,@($n, [Drawing.Image]::FromFile($p)) }
}
if (-not $imgs.Count) { "no pictures"; return }
$h = [int]($Width * $imgs[0][1].Height / $imgs[0][1].Width)
$rows = [math]::Ceiling($imgs.Count / $Columns)
$sheet = New-Object Drawing.Bitmap ($Width * $Columns), ($h * $rows)
$g = [Drawing.Graphics]::FromImage($sheet)
$g.InterpolationMode = 'HighQualityBicubic'
$font = New-Object Drawing.Font 'Consolas', 11
for ($i = 0; $i -lt $imgs.Count; $i++) {
    $x = ($i % $Columns) * $Width; $y = [math]::Floor($i / $Columns) * $h
    $g.DrawImage($imgs[$i][1], $x, $y, $Width, $h)
    $g.FillRectangle([Drawing.Brushes]::Black, $x, $y, 9 * $imgs[$i][0].Length + 8, 20)
    $g.DrawString($imgs[$i][0], $font, [Drawing.Brushes]::Yellow, $x + 2, $y + 1)
    $imgs[$i][1].Dispose()
}
$dest = "$root\work\$Out.png"
$sheet.Save($dest); $g.Dispose(); $sheet.Dispose()
"sheet -> $dest"
