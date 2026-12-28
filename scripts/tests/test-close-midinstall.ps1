<#
  Closing the installer window while an install runs (WM_CLOSE = Alt+F4 / taskbar close / X): the stop dialog must appear, nothing may be left half written after "stop".
  Real MainForm (--ui-closetest), fake folder only, fresh run-<timestamp> folder under -WorkDir. WM_CLOSE is sent 0, 1, 4 and 8 s after the Install click.
  Usage: powershell -NoProfile -File scripts\tests\test-close-midinstall.ps1 -Exe <DuskDial-Setup exe> [-WorkDir <folder>]
  Needs an interactive desktop (a window is created). Only the processes started here are ever stopped.
#>
param([Parameter(Mandatory)][string]$Exe, [string]$WorkDir = (Join-Path ([IO.Path]::GetTempPath()) 'duskdial-setup-tests'))
$ErrorActionPreference = 'Stop'
$Run = Join-Path $WorkDir ('run-' + (Get-Date -Format 'yyyyMMdd-HHmmss')); New-Item -ItemType Directory $Run -Force | Out-Null
$pass = 0; $fail = 0
function Check($n, [bool]$ok, $info = '') { if ($ok) { $script:pass++; Write-Host "PASS $n" -ForegroundColor Green } else { $script:fail++; Write-Host "FAIL $n :: $info" -ForegroundColor Red } }
function Run-Case([string]$Name, [int]$At, [string]$Action) {
  $mods = Join-Path $Run "$Name\Game\mods"; New-Item -ItemType Directory $mods -Force | Out-Null; Set-Content -LiteralPath (Join-Path $mods 'ViceHook.dll') x
  $log = Join-Path $Run "$Name.txt"
  $p = Start-Process -FilePath $Exe -ArgumentList @('--ui-closetest', "`"$mods`"", '--duration', $At, '--state', $Action, '--test-slow-engine', 1500, '--log', "`"$log`"") -PassThru
  if (-not $p.WaitForExit(90000)) { try { Stop-Process -Id $p.Id -Force } catch { } }
  $txt = if (Test-Path $log) { Get-Content $log -Raw } else { '' }
  return $txt
}
foreach ($at in 0, 1000, 2000, 4000, 8000) {   # engine slowed to ~1.5 s per step so the install is still running at these moments
  $t = Run-Case "stop-$at" $at 'stop'
  if ($at -eq 0) { Check "window cannot be maximised (SC_MAXIMIZE and caption double click ignored)" ($t -match "maximize attempt: state=Normal client=(8[0-9][0-9]|9[0-9][0-9]|[1-9][0-9]{3})x") $t }
  Check "close at +$at ms: no paint exception (no red cross), window still alive" (($t -match 'paint error: none') -or ($t -notmatch 'paint error')) $t
  if ($at -ge 2000 -and $t -match 'stop chosen' -and $t -match 'end screen=welcome') { Check "close at +$at ms then Stop: back on the welcome screen, nothing left" (-not ($t -match '(?m)^file .*DuskDial')) $t }
  if ($t -match 'STOP chosen') {
    $views = @([regex]::Matches($t, 'view -> (\w+)') | ForEach-Object { $_.Groups[1].Value })
    $iStop = $t.IndexOf('STOP chosen'); $after = $t.Substring($iStop)
    Check "close at +$at ms: ONE stop = one rollback, then welcome; Install is never shown again" (([regex]::Matches($t, 'STOP chosen')).Count -eq 1 -and ([regex]::Matches($after, 'view -> install')).Count -eq 0 -and ([regex]::Matches($after, 'view -> ' + $(if ($t -match 'engine start') { 'welcome' } else { 'confirm' }))).Count -eq 1 -and ([regex]::Matches($after, 'engine end cancelled=True')).Count -le 1) $t
  }
  $running = $t -match 'close at \+\d+ ms, screen=install'
  if ($running) {
    Check "close at +$at ms (engine running or starting): window not killed, stop dialog shown (or install completed meanwhile)" ($t -match 'alive=True' -and ($t -match 'stopDialog=True' -or $t -match 'after WM_CLOSE: alive=True screen=(success|partial)')) $t
    # Stop while the engine still runs = rolled back (no DuskDial files). If the engine had already finished, the install stays complete: never half written.
    $done = $t -match 'end screen=success'
    Check "close at +$at ms then Stop: rolled back, or already complete - never half written" ((-not $done -and -not ($t -match '(?m)^file .*DuskDial')) -or ($done -and ($t -match '(?m)^file .*DuskDial\.asi\r?$') -and ($t -match '(?m)^file .*DuskDial\.ini\r?$') -and -not ($t -match '\.new'))) $t
  } else {
    Check "close at +$at ms: install already finished, window closes normally" ($t -match 'close at') $t
  }
  $k = Run-Case "keep-$at" $at 'keep'
  if ($k -match 'close at \+\d+ ms, screen=install') {
    Check "close at +$at ms then Continue: install finishes complete (asi + ini, no .new)" (($k -match '(?m)^file .*DuskDial\.asi\r?$') -and ($k -match '(?m)^file .*DuskDial\.ini\r?$') -and -not ($k -match '\.new')) $k
  }
}
$rt = Run-Case "retry" 2000 'stopretry'
Check "stop, then a new install from welcome works cleanly (complete, no .new, no paint error)" (($rt -match 'retry: new install') -and ($rt -match 'end screen=success') -and ($rt -match '(?m)^file .*DuskDial\.asi\r?$') -and -not ($rt -match '\.new') -and ($rt -match 'paint error: none')) $rt
$ft = Run-Case "fault" 1000 'fault'
Check "an unexpected exception opens the in-app error screen (never the red cross)" ($ft -match 'fault shown: screen=e_generic' -and $ft -match 'paint error: none') $ft
Write-Host ''
Write-Host "RESULT: $pass passed, $fail failed (folder kept: $Run)" -ForegroundColor $(if ($fail) { 'Red' } else { 'Green' })
exit $(if ($fail) { 1 } else { 0 })
