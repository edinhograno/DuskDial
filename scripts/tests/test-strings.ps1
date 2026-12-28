<#
  Mojibake guard: fails if any installer source file or any string inside the built Setup exe contains UTF-8-read-as-Latin-1 sequences
  (A-tilde / A-circumflex followed by a C1/Latin-1 symbol, or the a-circumflex + euro-sign family).
  Usage: powershell -NoProfile -File scripts\tests\test-strings.ps1 -Exe <DuskDial-Setup exe> [-Src installer]
#>
param([Parameter(Mandatory)][string]$Exe, [string]$Src)
if (-not $Src) { $Src = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'installer' }
$ErrorActionPreference = 'Stop'
$pass = 0; $fail = 0
function Check($n, [bool]$ok, $info = '') { if ($ok) { $script:pass++; Write-Host "PASS $n" -ForegroundColor Green } else { $script:fail++; Write-Host "FAIL $n :: $info" -ForegroundColor Red } }
# UTF-8 read as Windows-1252/Latin-1: lead char A-tilde/A-circumflex/a-circumflex followed by ANY char a cp1252 decode can produce for a continuation byte (C1 controls, Latin-1 symbols, 0152-0178, 02C6, 02DC, 2013-203A, 20AC, 2122)
$rx = [regex]"[\u00C2-\u00C5\u00E2\u00EF][\u0080-\u00BF\u0152\u0153\u0160\u0161\u0178\u017D\u017E\u0192\u02C6\u02DC\u2013-\u203A\u20AC\u2122]"
$bad = @()
foreach ($f in (Get-ChildItem -LiteralPath $Src -Recurse -File | Where-Object { $_.Extension -in '.cs', '.ps1', '.txt', '.md', '.manifest' })) {
  $t = [IO.File]::ReadAllText($f.FullName, [Text.Encoding]::UTF8)
  foreach ($m in $rx.Matches($t)) { $bad += "$($f.Name): ...$($t.Substring([Math]::Max(0,$m.Index-12), [Math]::Min(30, $t.Length-[Math]::Max(0,$m.Index-12))))..." }
}
Check 'no mojibake in installer sources' ($bad.Count -eq 0) ($bad -join "`n")
# the exe keeps .NET strings as UTF-16LE (#US heap): decode the whole file that way, both alignments, and look for the same sequences
$bytes = [IO.File]::ReadAllBytes($Exe); $hits = @()
# the exe also holds PNG/font/code bytes that decode to random symbols: a real string hit sits right after a plain letter, digit, space or punctuation
$rxe = [regex]("(?<=[A-Za-z0-9 .,;:!?])" + $rx.ToString())
foreach ($off in 0, 1) { $s = [Text.Encoding]::Unicode.GetString($bytes, $off, $bytes.Length - $off - (($bytes.Length - $off) % 2)); foreach ($m in $rxe.Matches($s)) { $hits += $m.Value } }
Check 'no mojibake in strings of the built exe' ($hits.Count -eq 0) ("$($hits.Count) hits")
Write-Host ''
Write-Host "RESULT: $pass passed, $fail failed" -ForegroundColor $(if ($fail) { 'Red' } else { 'Green' })
exit $(if ($fail) { 1 } else { 0 })
