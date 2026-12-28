# Builds from a finished Release build (CI and local):
#   dist\DuskDial-vX.Y.Z.zip         plugin zip: the ONLY asset the in-game updater downloads (flat, fixed content, unchanged)
#   dist\DuskDial-Setup-vX.Y.Z.exe   player-facing installer (embeds the very same DuskDial.asi), built with the csc that ships with Windows
#   dist\SHA256SUMS.txt              one line per asset (both covered by the release signature)
param([string]$Asi = 'build\Release\DuskDial.asi', [string]$OutDir = 'dist')
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
$v = (Get-Content VERSION -TotalCount 1).Trim()
if ($v -notmatch '^\d+\.\d+\.\d+(-beta\.\d+)?$') { throw "bad VERSION: $v" }
if (-not (Test-Path $Asi)) { throw "missing $Asi" }
if ((Get-Item $Asi).Length -gt 5MB) { throw 'DuskDial.asi larger than 5 MB' }
$Out = if ([IO.Path]::IsPathRooted($OutDir)) { $OutDir } else { Join-Path $Root $OutDir }
if (Test-Path $Out) { Remove-Item $Out -Recurse -Force }
$stage = Join-Path $Out 'stage'
New-Item -ItemType Directory $stage | Out-Null
Copy-Item $Asi (Join-Path $stage 'DuskDial.asi')
Copy-Item 'dist-files\DuskDial.ini' $stage
Copy-Item 'README.md','LICENSE','NOTICE.md' $stage
$zip = Join-Path $Out "DuskDial-v$v.zip"
# flat entries only, sorted, fixed mtime (updater rejects dirs, '..', absolute paths)
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$fs = [IO.File]::Create($zip)
$za = New-Object IO.Compression.ZipArchive($fs, [IO.Compression.ZipArchiveMode]::Create)
foreach ($f in (Get-ChildItem $stage -File | Sort-Object Name)) {
  $e = $za.CreateEntry($f.Name, [IO.Compression.CompressionLevel]::Optimal)
  $e.LastWriteTime = [DateTimeOffset]::new(2026,1,1,0,0,0,[TimeSpan]::Zero)
  $s = $e.Open(); $b = [IO.File]::ReadAllBytes($f.FullName); $s.Write($b,0,$b.Length); $s.Dispose()
}
$za.Dispose(); $fs.Dispose()
Remove-Item $stage -Recurse -Force
# installer exe: same asi as the zip, then prove it (embedded hash == zip asi hash)
& "$PSScriptRoot\build-installer.ps1" -Asi $Asi -OutDir $Out
$exe = Join-Path $Out "DuskDial-Setup-v$v.exe"
$hashLog = Join-Path $Out 'asi-hash.txt'
$p = Start-Process -FilePath (Resolve-Path $exe).Path -ArgumentList '--asi-hash', '--log', "`"$hashLog`"" -Wait -PassThru -WindowStyle Hidden
if ($p.ExitCode -ne 0) { throw 'installer exe could not report its embedded asi hash' }
$embedded = (Get-Content $hashLog -TotalCount 1).Trim(); Remove-Item $hashLog -Force
if ($embedded -ne (Get-FileHash $Asi -Algorithm SHA256).Hash.ToLower()) { throw 'installer embeds a different DuskDial.asi than the zip' }
$lines = foreach ($f in $zip, $exe) { "{0}  {1}" -f (Get-FileHash $f -Algorithm SHA256).Hash.ToLower(), (Split-Path -Leaf $f) }
[IO.File]::WriteAllText((Join-Path $Out 'SHA256SUMS.txt'), (($lines -join "`n") + "`n"))
Write-Host ($lines -join "`n")