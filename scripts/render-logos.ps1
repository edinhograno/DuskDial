# Dev-time only: renders the OFFICIAL logo SVGs (assets\logos) to exact-size PNGs with alpha into installer\art\ using Edge or Chrome headless.
# The PNGs are committed, so CI/builds never need a browser. Nothing is recolored, redrawn or scaled at runtime.
#   mark-16/24/32 : the dedicated small art (duskdial-16.svg for 16, duskdial-32.svg for 24 and 32): NEVER the big mark scaled down
#   mark-48/64    : duskdial-64.svg;  mark-128/160/256/320 : duskdial-mark.svg
#   lockup-dark / lockup-light / lockup-white : heights 28/56/84 px (1x/2x/3x), width keeps the lockup ratio 386:100
param([switch]$Force)
$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Logos = Join-Path $Root 'assets\logos'; $Out = Join-Path $Root 'installer\art'
$browser = @("${env:ProgramFiles(x86)}\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Microsoft\Edge\Application\msedge.exe", "$env:ProgramFiles\Google\Chrome\Application\chrome.exe") | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $browser) { throw 'Edge or Chrome is required to render the SVGs (dev-time only)' }
New-Item -ItemType Directory -Force $Out | Out-Null
$tmp = Join-Path ([IO.Path]::GetTempPath()) ('duskdial-art-' + [guid]::NewGuid().ToString('N')); New-Item -ItemType Directory $tmp | Out-Null
function Render([string]$svg, [int]$w, [int]$h, [string]$name) {
  $uri = ([Uri](Join-Path $Logos $svg)).AbsoluteUri
  $html = Join-Path $tmp ($name + '.html')
  "<!doctype html><html><body style=`"margin:0;background:transparent;overflow:hidden`"><img src=`"$uri`" width=`"$w`" height=`"$h`" style=`"display:block`"></body></html>" | Set-Content $html -Encoding UTF8
  $final = Join-Path $Out ($name + '.png')
  if ((Test-Path $final) -and -not $Force) { return }
  $png = Join-Path $tmp ($name + '.out.png')   # render beside the temp profile, replace the committed PNG only after a good render
  for ($try = 0; $try -lt 5 -and -not (Test-Path $png); $try++) {
  # headless Edge may linger after writing the screenshot: start it, wait for the file, then stop only that process tree
  $proc = Start-Process -FilePath $browser -PassThru -WindowStyle Hidden -ArgumentList @('--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
    '--default-background-color=00000000', "--user-data-dir=`"$tmp\profile`"", "--window-size=$w,$h", "--screenshot=`"$png`"", ([Uri]$html).AbsoluteUri)
  $t = 0; while ($t -lt 160) { Start-Sleep -Milliseconds 250; $t++; if ((Test-Path $png) -and (Get-Item $png).Length -gt 0) { Start-Sleep -Milliseconds 300; break } }
  Get-CimInstance Win32_Process -Filter "Name=''" | Where-Object { $_.CommandLine -like "*$tmp*" } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force -ErrorAction SilentlyContinue }
  }
  if (-not (Test-Path $png)) { throw "render failed: $name" }
  Copy-Item $png $final -Force
}
try {
  Render 'duskdial-16.svg' 16 16 'mark-16'
  foreach ($s in 24, 32) { Render 'duskdial-32.svg' $s $s "mark-$s" }
  foreach ($s in 48, 64) { Render 'duskdial-64.svg' $s $s "mark-$s" }
  foreach ($s in 128, 160, 256, 320) { Render 'duskdial-mark.svg' $s $s "mark-$s" }
  Render 'duskdial-lockup-dark.svg' 248 64 'lockup-dark-248x64'   # in-game panel texture (124x32 at 2x)
  foreach ($v in @(@('dark', 'duskdial-lockup-dark.svg'), @('light', 'duskdial-lockup-light.svg'), @('white', 'duskdial-lockup-mono-white.svg'))) {
    foreach ($h in 28, 56, 84) { Render $v[1] ([int][math]::Round($h * 3.86)) $h ("lockup-$($v[0])-h$h") }
  }
} finally { Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }
Get-ChildItem $Out -Filter *.png | ForEach-Object { '{0} {1}' -f $_.Name, $_.Length }
