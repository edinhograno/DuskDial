<#
  Uninstall-restores-the-original tests for DuskDial-Setup (SPEC 13.13).
  Drives the built exe through its CLI. Non-destructive: every case lives in a fresh run-<timestamp> folder
  under -WorkDir (default: a new folder in the system temp directory); nothing outside it is touched, nothing is deleted recursively.
  Usage: powershell -NoProfile -File scripts\tests\test-uninstall-restore.ps1 -Exe <path to DuskDial-Setup-vX.Y.Z.exe> [-WorkDir <folder>]
#>
param([Parameter(Mandatory)][string]$Exe, [string]$WorkDir = (Join-Path ([IO.Path]::GetTempPath()) 'duskdial-setup-tests'))
$ErrorActionPreference = 'Stop'
$Run = Join-Path $WorkDir ('run-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory $Run -Force | Out-Null
$pass = 0; $fail = 0; $n = 0
function Check($name, [bool]$ok, $info = '') { if ($ok) { $script:pass++; Write-Host "PASS $name" -ForegroundColor Green } else { $script:fail++; Write-Host "FAIL $name :: $info" -ForegroundColor Red } }
function Run([string[]]$a) {
  $script:n++; $log = "$Run\log$($script:n).txt"
  $q = @($a + @('--log', $log, '--lang', 'en')) | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }
  $p = Start-Process -FilePath $Exe -ArgumentList $q -Wait -PassThru -WindowStyle Hidden
  [pscustomobject]@{ Code = $p.ExitCode; Out = "$(if (Test-Path $log) { Get-Content $log -Raw -Encoding UTF8 })" }
}
function NewMods($name, [bool]$withOriginal) {
  $m = "$Run\$name\mods"; New-Item -ItemType Directory $m -Force | Out-Null
  Set-Content "$m\ViceHook.dll" x; Set-Content "$m\Other.asi" other
  if ($withOriginal) { [IO.File]::WriteAllBytes("$m\DuskDial.asi", [Text.Encoding]::ASCII.GetBytes('ORIGINAL-FOREIGN-BUILD-' + $name)) }
  $m
}
function Get-Sha($p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash }
function Baks($m) { @(Get-ChildItem $m -Filter 'DuskDial*.asi.bak' -ErrorAction SilentlyContinue) }
function Leftovers($m) { @(Get-ChildItem $m -Force | Where-Object { $_.Name -match '\.(new|restore|old-restore)$|\.old\.' }) }

# ---- A: an older foreign build existed, DuskDial installed twice, uninstall puts the original back byte for byte
$m = NewMods 'A' $true; $orig = Get-Sha "$m\DuskDial.asi"
[void](Run @('--folder', $m, '--yes')); Start-Sleep 1; [void](Run @('--folder', $m, '--yes'))
Add-Content "$m\DuskDial.ini" '; mine'
Check 'A: after two installs the asi is a DuskDial build' ((Get-Sha "$m\DuskDial.asi") -ne $orig)
$r = Run @('--uninstall', '--folder', $m, '--yes', '--dry-run')
Check 'A: dry-run changes nothing and says "would"' ($r.Code -eq 0 -and (Get-Sha "$m\DuskDial.asi") -ne $orig -and $r.Out -match 'would' -and $r.Out -notmatch 'Restored') $r.Out
$r = Run @('--uninstall', '--folder', $m, '--yes')
Check 'A: uninstall exits 0 and restores the original byte for byte' ($r.Code -eq 0 -and (Get-Sha "$m\DuskDial.asi") -eq $orig) $r.Out
Check 'A: output says previous version' ($r.Out -match 'previous version') $r.Out
Check 'A: DuskDial backups gone after restore' ((Baks $m).Count -eq 0) ((Baks $m).Name -join ',')
Check 'A: DuskDial.ini and other mods kept' ((Test-Path "$m\DuskDial.ini") -and (Get-Content "$m\DuskDial.ini" -Raw) -match '; mine' -and (Test-Path "$m\Other.asi") -and (Test-Path "$m\ViceHook.dll"))
Check 'A: no leftover .new/.restore/.old-restore/.old files' ((Leftovers $m).Count -eq 0) ((Leftovers $m).Name -join ',')

# ---- B: no original: asi removed, nothing restored, backups kept unless --remove-backups
$m = NewMods 'B' $false
[void](Run @('--folder', $m, '--yes')); Start-Sleep 1; [void](Run @('--folder', $m, '--yes'))
$r = Run @('--uninstall', '--folder', $m, '--yes')
Check 'B: asi removed, no restore' ($r.Code -eq 0 -and -not (Test-Path "$m\DuskDial.asi") -and $r.Out -notmatch 'previous version') $r.Out
Check 'B: backups kept by default' ((Baks $m).Count -ge 1)
$r = Run @('--uninstall', '--folder', $m, '--yes', '--remove-backups')
Check 'B: --remove-backups clears them' ($r.Code -eq 0 -and (Baks $m).Count -eq 0)

# ---- E: the OLDEST backup is a DuskDial build, a later foreign one must be ignored
$m = NewMods 'E' $false
[void](Run @('--folder', $m, '--yes')); Start-Sleep 1; [void](Run @('--folder', $m, '--yes'))
[IO.File]::WriteAllBytes("$m\DuskDial-29990101-000000.asi.bak", [Text.Encoding]::ASCII.GetBytes('LATER-FOREIGN'))
$r = Run @('--uninstall', '--folder', $m, '--yes')
Check 'E: oldest backup is DuskDial, later foreign backup ignored, no restore' ($r.Code -eq 0 -and -not (Test-Path "$m\DuskDial.asi") -and $r.Out -notmatch 'previous version') $r.Out

# ---- D: read-only asi: uninstall fails with nothing changed; after clearing read-only it restores
$m = NewMods 'D' $true; $orig = Get-Sha "$m\DuskDial.asi"
[void](Run @('--folder', $m, '--yes'))
$inst = Get-Sha "$m\DuskDial.asi"; (Get-Item "$m\DuskDial.asi").IsReadOnly = $true
$r = Run @('--uninstall', '--folder', $m, '--yes')
Check 'D: read-only asi -> failure exit code, file unchanged' ($r.Code -ne 0 -and (Get-Sha "$m\DuskDial.asi") -eq $inst) "code=$($r.Code) $($r.Out)"
(Get-Item "$m\DuskDial.asi").IsReadOnly = $false
$r = Run @('--uninstall', '--folder', $m, '--yes')
Check 'D: after clearing read-only the original is restored' ($r.Code -eq 0 -and (Get-Sha "$m\DuskDial.asi") -eq $orig) $r.Out

# ---- F: five installs (backup pruning) must never prune the original
$m = NewMods 'F' $true; $orig = Get-Sha "$m\DuskDial.asi"
1..5 | ForEach-Object { [void](Run @('--folder', $m, '--yes')); Start-Sleep 1 }
$r = Run @('--uninstall', '--folder', $m, '--yes')
Check 'F: original survives pruning and is restored' ($r.Code -eq 0 -and (Get-Sha "$m\DuskDial.asi") -eq $orig) $r.Out

Write-Host ("`nRESULT: {0} passed, {1} failed (folder kept: {2})" -f $pass, $fail, $Run)
exit $fail
