# Writes name.h: the name on the start screen as a small grey picture. Run on Windows: .\New-SplashName.ps1 -Text EriSonic -Accent 3
# -Accent: which letter gets the colours of the record, counted from 0
param([Parameter(Mandatory)][string]$Text, [string]$Font = 'Segoe UI Light', [float]$Size = 46, [int]$Gap = 7, [int]$Accent = -1)
Add-Type -AssemblyName System.Drawing
$f = [Drawing.Font]::new($Font, $Size, [Drawing.GraphicsUnit]::Pixel); if ($f.Name -ne $Font) { throw "no font $Font" }
$b = [Drawing.Bitmap]::new(900, 120); $g = [Drawing.Graphics]::FromImage($b); $g.TextRenderingHint = 'AntiAliasGridFit'; $g.Clear('Black')
$form = [Drawing.StringFormat]::GenericTypographic; $form.FormatFlags = $form.FormatFlags -bor 'MeasureTrailingSpaces'; $x = 20.0; $n = 0; $a0 = $a1 = 0
foreach ($c in $Text.ToCharArray()) { if ($n -eq $Accent) { $a0 = $x - $Gap / 2 }; $g.DrawString("$c", $f, [Drawing.Brushes]::White, $x, 20, $form); $x += $g.MeasureString("$c", $f, 900, $form).Width + $Gap; if ($n -eq $Accent) { $a1 = $x - $Gap / 2 }; $n++ }
$g.Dispose(); $x0 = 900; $x1 = 0; $y0 = 120; $y1 = 0
for ($y = 0; $y -lt 120; $y++) { for ($i = 0; $i -lt 900; $i++) { if ($b.GetPixel($i, $y).G) { $x0 = [Math]::Min($x0, $i); $x1 = [Math]::Max($x1, $i); $y0 = [Math]::Min($y0, $y); $y1 = [Math]::Max($y1, $y) } } }
$w = $x1 - $x0 + 1; $h = $y1 - $y0 + 1; if ($w -gt 300 -or $h -gt 60) { throw "$w x $h is too large: use a smaller -Size or -Gap" }
$o = "/* `"$Text`", made by New-SplashName.ps1 */`nenum { NAME_W = $w, NAME_H = $h, ACCENT_0 = $([int][Math]::Max(0, $a0 - $x0)), ACCENT_1 = $([int][Math]::Max(0, $a1 - $x0)) };`nstatic const unsigned char name_dots[] = {`n"
for ($y = $y0; $y -le $y1; $y++) { $o += (($x0..$x1 | ForEach-Object { $b.GetPixel($_, $y).G }) -join ',') + ",`n" }
[IO.File]::WriteAllText("$PSScriptRoot\name.h", "$o};`n"); "$Text`: $w x $h"
