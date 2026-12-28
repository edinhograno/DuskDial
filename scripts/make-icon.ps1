# Builds installer\DuskDial.ico from the pre-rendered official art in installer\art (see scripts\render-logos.ps1).
# Frames are used AS IS (32-bit PNG with alpha): 16 <- duskdial-16.svg, 24 and 32 <- duskdial-32.svg, 48/64 <- duskdial-64.svg,
# 128/256 <- duskdial-mark.svg. Nothing is downscaled from the big mark. 24 px comes from the 32 art (the manual's choice).
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$sizes = 256, 128, 64, 48, 32, 24, 16
$pngs = @(); foreach ($s in $sizes) { $f = Join-Path $Root "installer\art\mark-$s.png"; if (-not (Test-Path $f)) { throw "missing $f (run scripts\render-logos.ps1)" }; $pngs += ,([IO.File]::ReadAllBytes($f)) }
$ms = New-Object IO.MemoryStream; $bw = New-Object IO.BinaryWriter $ms
$bw.Write([uint16]0); $bw.Write([uint16]1); $bw.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
  $s = $sizes[$i]; $b = if ($s -ge 256) { 0 } else { $s }
  $bw.Write([byte]$b); $bw.Write([byte]$b); $bw.Write([byte]0); $bw.Write([byte]0); $bw.Write([uint16]1); $bw.Write([uint16]32)
  $bw.Write([uint32]$pngs[$i].Length); $bw.Write([uint32]$offset); $offset += $pngs[$i].Length
}
foreach ($p in $pngs) { $bw.Write($p) }
[IO.File]::WriteAllBytes((Join-Path $Root 'installer\DuskDial.ico'), $ms.ToArray())
Write-Host 'installer\DuskDial.ico written from installer\art'
