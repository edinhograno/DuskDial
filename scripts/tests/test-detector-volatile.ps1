<#
  Detector rules for temp and Downloads folders (a ViceHook per-process copy in %TEMP% is not a game; an unpacked archive in Downloads is never rated Sure).
  Fake folders only, in a fresh run-<timestamp> folder under -WorkDir. Usage: powershell -NoProfile -File scripts\tests\test-detector-volatile.ps1 -Exe <DuskDial-Setup exe> [-WorkDir <folder>] NOTE: -WorkDir must NOT be under %TEMP% (the detector drops %TEMP% candidates, so the last check would fail).
#>
param([Parameter(Mandatory)][string]$Exe, [string]$WorkDir = (Join-Path ([IO.Path]::GetTempPath()) 'duskdial-setup-tests'))
$ErrorActionPreference = 'Stop'
$Run = Join-Path $WorkDir ('run-' + (Get-Date -Format 'yyyyMMdd-HHmmss')); New-Item -ItemType Directory $Run -Force | Out-Null
$pass = 0; $fail = 0
function Check($n, [bool]$ok, $info = '') { if ($ok) { $script:pass++; Write-Host "PASS $n" -ForegroundColor Green } else { $script:fail++; Write-Host "FAIL $n :: $info" -ForegroundColor Red } }
function Mk($rel) { $p = Join-Path $Run $rel; New-Item -ItemType Directory (Split-Path $p) -Force | Out-Null; Set-Content -LiteralPath $p x }
function Detect([string[]]$extra) {
  $log = "$Run\detect.txt"; if (Test-Path $log) { Remove-Item $log }
  $q = @('--detect', '--isolated', '--log', $log) + $extra | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
  [void](Start-Process -FilePath $Exe -ArgumentList $q -Wait -PassThru -WindowStyle Hidden)
  if (Test-Path $log) { @(Get-Content $log -Encoding UTF8 | Where-Object { $_.Trim() }) } else { @() }
}
Mk 'Games\VODKA real\mods\ViceHook.dll'; Mk 'Games\VODKA real\VODKA.exe'
Mk 'Temp\ViceHook\1234-1\mods\ViceHook.dll'
Mk 'Downloads\Kerosene-0.13.1-alpha\mods\ViceHook.dll'
$roots = @('--search-root', "$Run\Games", '--search-root', "$Run\Temp", '--search-root', "$Run\Downloads", '--temp-root', "$Run\Temp", '--download-root', "$Run\Downloads")
$out = Detect $roots
Check 'the real game folder is still listed (not hidden by the temp and Downloads rules)' (@($out | Where-Object { $_ -match 'VODKA real' }).Count -eq 1) ($out -join "`n")
Check 'a folder under %TEMP% is not listed at all' (@($out | Where-Object { $_ -match '1234-1' }).Count -eq 0) ($out -join "`n")
Check 'an unpacked archive in Downloads is never Sure' (@($out | Where-Object { $_ -match 'Kerosene' -and $_ -match '\|Sure\|' }).Count -eq 0 -and @($out | Where-Object { $_ -match 'Kerosene' }).Count -eq 1) ($out -join "`n")
$out2 = Detect @('--search-root', "$Run\Downloads")
Check 'without the Downloads stand-in the same folder is not penalised by the test roots' (@($out2).Count -ge 1)
Write-Host ("`nRESULT: {0} passed, {1} failed (folder kept: {2})" -f $pass, $fail, $Run)
exit $fail
