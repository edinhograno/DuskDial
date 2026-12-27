# Builds dist\DuskDial-vX.Y.Z.zip + dist\SHA256SUMS.txt from a finished Release build (CI and local).
param([string]$Asi = 'build\Release\DuskDial.asi')
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
$v = (Get-Content VERSION -TotalCount 1).Trim()
if ($v -notmatch '^\d+\.\d+\.\d+(-beta\.\d+)?$') { throw "bad VERSION: $v" }
if (-not (Test-Path $Asi)) { throw "missing $Asi" }
if ((Get-Item $Asi).Length -gt 5MB) { throw 'DuskDial.asi larger than 5 MB' }
if (Test-Path 'dist') { Remove-Item dist -Recurse -Force }
$stage = Join-Path $Root 'dist\stage'
New-Item -ItemType Directory $stage | Out-Null
Copy-Item $Asi (Join-Path $stage 'DuskDial.asi')
Copy-Item 'dist-files\DuskDial.ini' $stage
Copy-Item 'README.md','LICENSE','NOTICE.md' $stage
$zip = "dist\DuskDial-v$v.zip"
# flat entries only, sorted, fixed mtime (updater rejects dirs, '..', absolute paths)
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$fs = [IO.File]::Create((Join-Path $Root $zip))
$za = New-Object IO.Compression.ZipArchive($fs, [IO.Compression.ZipArchiveMode]::Create)
foreach ($f in (Get-ChildItem $stage -File | Sort-Object Name)) {
  $e = $za.CreateEntry($f.Name, [IO.Compression.CompressionLevel]::Optimal)
  $e.LastWriteTime = [DateTimeOffset]::new(2026,1,1,0,0,0,[TimeSpan]::Zero)
  $s = $e.Open(); $b = [IO.File]::ReadAllBytes($f.FullName); $s.Write($b,0,$b.Length); $s.Dispose()
}
$za.Dispose(); $fs.Dispose()
Remove-Item $stage -Recurse -Force
$h = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
[IO.File]::WriteAllText((Join-Path $Root 'dist\SHA256SUMS.txt'), "$h  DuskDial-v$v.zip`n")
Write-Host "dist\DuskDial-v$v.zip  sha256=$h"
