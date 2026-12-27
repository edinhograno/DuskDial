# Prints the CHANGELOG.md section of a version (without leading v) to stdout; falls back to a generic line.
param([Parameter(Mandatory)][string]$Version)
if ($Version -notmatch '^\d+\.\d+\.\d+(-beta\.\d+)?$') { throw 'bad version' }
$lines = Get-Content (Join-Path (Split-Path -Parent $PSScriptRoot) 'CHANGELOG.md')
$out = @(); $on = $false
foreach ($l in $lines) {
  if ($l -match '^## \[') { if ($on) { break }; if ($l -match ('^## \[' + [regex]::Escape($Version) + '\]')) { $on = $true; continue } }
  if ($on) { $out += $l }
}
if (-not $out) { throw "CHANGELOG.md has no section for $Version" }
$out -join "`n"
