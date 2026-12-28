# Builds dist\DuskDial-Setup-vX.Y.Z.exe: one self-contained installer (DuskDial.asi + DuskDial.ini embedded).
# Uses only the C# compiler that ships with Windows (.NET Framework 4.x): no SDK, no NuGet, no downloads.
param([string]$Asi = 'build\Release\DuskDial.asi', [string]$OutDir = 'dist', [switch]$SkipSmoke)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
$v = (Get-Content VERSION -TotalCount 1).Trim()
if ($v -notmatch '^(\d+\.\d+\.\d+)(-beta\.\d+)?$') { throw "bad VERSION: $v" }
$ver4 = $Matches[1] + '.0'
if (-not (Test-Path $Asi)) { throw "missing $Asi" }
if ((Get-Item $Asi).Length -gt 5MB) { throw 'DuskDial.asi larger than 5 MB' }
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) { throw 'csc.exe (.NET Framework 4.x) not found' }
if (-not (Test-Path installer\DuskDial.ico)) { & "$PSScriptRoot\make-icon.ps1" }
New-Item -ItemType Directory -Force $OutDir | Out-Null
$out = Join-Path $OutDir "DuskDial-Setup-v$v.exe"
if (Test-Path $out) { Remove-Item $out -Force }
$tmp = Join-Path ([IO.Path]::GetTempPath()) ('duskdial-build-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory $tmp | Out-Null
try {
  $info = Join-Path $tmp 'AssemblyInfo.cs'
  @"
using System.Reflection;
[assembly: AssemblyTitle("DuskDial Setup")]
[assembly: AssemblyProduct("DuskDial")]
[assembly: AssemblyCompany("DuskDial project")]
[assembly: AssemblyCopyright("MIT License")]
[assembly: AssemblyDescription("Installer for the DuskDial speedometer plugin")]
[assembly: AssemblyVersion("$ver4")]
[assembly: AssemblyFileVersion("$ver4")]
[assembly: AssemblyInformationalVersion("$v")]
"@ | Set-Content $info -Encoding UTF8
  $dd = Join-Path $Root 'dist-files\DuskDial.ini'
  # official logo art (Art.<name>.png) and Nunito fonts + OFL (Font.<file>) as managed resources; see installer\art, installer\fonts
  $resArt = Get-ChildItem installer\art -Filter *.png | ForEach-Object { "/resource:$($_.FullName),Art.$($_.Name)" }
  $resFonts = Get-ChildItem installer\fonts -File | Where-Object { $_.Name -ne 'SHA256SUMS.txt' } | ForEach-Object { "/resource:$($_.FullName),Font.$($_.Name)" }
  $args = @('/nologo', '/target:winexe', '/optimize+', '/platform:anycpu', '/warn:4', "/out:$out",
    '/win32manifest:installer\app.manifest', '/win32icon:installer\DuskDial.ico',
    "/resource:$((Resolve-Path $Asi).Path),DuskDial.asi", "/resource:$dd,DuskDial.ini", $resArt, $resFonts,
    '/r:System.dll', '/r:System.Core.dll', '/r:System.Windows.Forms.dll', '/r:System.Drawing.dll', (Get-ChildItem installer -Filter *.cs | ForEach-Object { $_.FullName }), $info)
  $args = $args | ForEach-Object { $_ }
  & $csc @args
  if ($LASTEXITCODE -ne 0) { throw "csc failed ($LASTEXITCODE)" }
} finally { Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }
$h = (Get-FileHash $out -Algorithm SHA256).Hash.ToLower()
Write-Host "$out  sha256=$h  ($((Get-Item $out).Length) bytes)"
# Hard gate: the freshly built exe must really start (window, responsive, drawn, closes with 0). Needs an interactive desktop; -SkipSmoke only for headless CI agents.
# Hard gate: no mojibake in the sources or in the strings of the built exe (also runs inside package.ps1 because it calls this script)
& powershell -NoProfile -File (Join-Path $PSScriptRoot 'tests\test-strings.ps1') -Exe $out
if ($LASTEXITCODE -ne 0) { Remove-Item $out -Force -ErrorAction SilentlyContinue; throw "string/mojibake test FAILED: $out removed" }
if (-not $SkipSmoke) {
  & powershell -NoProfile -File (Join-Path $PSScriptRoot 'tests\test-launch-smoke.ps1') -Exe $out
  if ($LASTEXITCODE -ne 0) { Remove-Item $out -Force -ErrorAction SilentlyContinue; throw "real-launch smoke test FAILED: $out removed" }
}
