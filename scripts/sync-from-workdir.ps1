# Re-copies plugin source and logos from the working folder so the repo stays current.
param([string]$Work = $env:DUSKDIAL_WORKDIR)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
if (-not $Work) { throw 'pass -Work <folder that contains plugin\src and branding\logos> or set DUSKDIAL_WORKDIR' }
$src = Join-Path $Work 'plugin\src'
if (-not (Test-Path $src)) { throw "not found: $src" }
robocopy $src (Join-Path $Root 'src') /MIR /XF *.bak* /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy src failed ($LASTEXITCODE)" }
$logos = Join-Path $Work 'branding\logos'
New-Item -ItemType Directory -Force (Join-Path $Root 'assets\logos') | Out-Null
Get-ChildItem $logos -Filter 'duskdial-*' | Copy-Item -Destination (Join-Path $Root 'assets\logos') -Force
# keep VERSION equal to DD_VERSION (single source: src\updater\dd_update_config.h)
$h = Join-Path $Root 'src\updater\dd_update_config.h'
if (Test-Path $h) {
  $m = Select-String -Path $h -Pattern 'DD_VERSION\s+"([^"]+)"'
  if ($m) { Set-Content (Join-Path $Root 'VERSION') $m.Matches[0].Groups[1].Value }
}
$global:LASTEXITCODE = 0
Write-Host 'Synced. Review with: git status'
