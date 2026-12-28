# Saca Akaname.ico del mismo dibujo que Akaname.icns: .\windows\icono.ps1
# En macOS el icono lleva un margen transparente; en Windows se vería pequeño, así que se recorta.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot
$icns = [IO.File]::ReadAllBytes("$root\Akaname.icns")
$big = $null
for ($at = 8; $at -lt $icns.Length; $at += $size) {
    $kind = [Text.Encoding]::ASCII.GetString($icns, $at, 4)
    $size = [Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($icns, $at + 4))
    if ($size -lt 8) { throw "Akaname.icns está dañado" }
    if ($kind -eq 'ic10') { $big = [Drawing.Image]::FromStream([IO.MemoryStream]::new($icns, $at + 8, $size - 8)) }
}
if (-not $big) { throw 'Akaname.icns no trae la imagen de 1024' }
$sizes = 16, 20, 24, 32, 40, 48, 64, 128, 256
$images = foreach ($n in $sizes) {
    $b = [Drawing.Bitmap]::new($n, $n, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [Drawing.Graphics]::FromImage($b)
    $g.InterpolationMode = 'HighQualityBicubic'; $g.PixelOffsetMode = 'HighQuality'; $g.CompositingQuality = 'HighQuality'
    $g.DrawImage($big, [Drawing.Rectangle]::new(0, 0, $n, $n), 84, 84, 856, 856, 'Pixel')
    $g.Dispose()
    $m = [IO.MemoryStream]::new(); $b.Save($m, [Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
    , $m.ToArray()
}
$out = [IO.MemoryStream]::new(); $w = [IO.BinaryWriter]::new($out)
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$at = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $side = [byte]($sizes[$i] % 256)
    $w.Write($side); $w.Write($side); $w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]32)
    $w.Write([uint32]$images[$i].Length); $w.Write([uint32]$at)
    $at += $images[$i].Length
}
foreach ($i in $images) { $w.Write([byte[]]$i) }
[IO.File]::WriteAllBytes("$root\Akaname.ico", $out.ToArray())
"$root\Akaname.ico"
