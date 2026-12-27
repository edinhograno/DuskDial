# Fails if files or commits contain personal data or local absolute paths. Extra regexes: .privacy-extra (untracked, one per line).
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
Set-Location $Root
$patterns = @(
  '[A-Za-z]:\\[Uu]sers\\[^\\\s"'']+', '/c/[Uu]sers/', '/home/[a-z]',
  '[A-Za-z]:\\Games\\', 'ports-vicecity', 'velocimetro-custom',
  '[A-Za-z0-9._%+-]+@(gmail|hotmail|outlook|yahoo|icloud|proton)[A-Za-z.]*',
  'BEGIN (OPENSSH |RSA |EC )?PRIVATE KEY', 'ghp_[A-Za-z0-9]{20,}', 'github_pat_[A-Za-z0-9_]{20,}'
)
$extra = Join-Path $Root '.privacy-extra'
if (Test-Path $extra) { $patterns += (Get-Content $extra | Where-Object { $_ -and -not $_.StartsWith('#') }) }
$bad = 0
$files = Get-ChildItem $Root -Recurse -File -Force | Where-Object {
  $_.FullName -notmatch '\\(\.git|build|deps|dist)\\' -and $_.Extension -notin '.png','.asi','.lib','.zip','.dll'
}
foreach ($f in $files) {
  $rel = $f.FullName.Substring($Root.Length + 1)
  if ($rel -in 'scripts\privacy-scan.ps1', '.privacy-extra') { continue }
  foreach ($p in $patterns) {
    foreach ($x in (Select-String -CaseSensitive -Path $f.FullName -Pattern $p -ErrorAction SilentlyContinue)) {
      Write-Host "${rel}:$($x.LineNumber): matches /$p/" -ForegroundColor Red; $bad++
    }
  }
}
foreach ($f in (Get-ChildItem $Root -Recurse -File -Filter *.png | Where-Object { $_.FullName -notmatch '\\\.git\\' })) {
  $t = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($f.FullName))
  if (($t -cmatch '\\Users\\') -or ($patterns | Where-Object { $t -cmatch $_ })) { Write-Host "$($f.Name): personal string in metadata" -ForegroundColor Red; $bad++ }
}
if (Test-Path .git) {
  $ids = git log --all --format='%an <%ae>|%cn <%ce>' 2>$null | Sort-Object -Unique
  foreach ($i in $ids) { if ($i -ne 'DuskDial <noreply@example.invalid>|DuskDial <noreply@example.invalid>') { Write-Host "commit identity not neutral: $i" -ForegroundColor Red; $bad++ } }
  foreach ($p in $patterns) { if (git log --all --format='%B' 2>$null | Select-String -CaseSensitive $p) { Write-Host "commit message matches /$p/" -ForegroundColor Red; $bad++ } }
}
if ($bad) { Write-Host "privacy-scan FAILED ($bad)" -ForegroundColor Red; exit 1 }
Write-Host 'privacy-scan OK'
