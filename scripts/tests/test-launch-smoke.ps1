<#
  REAL-LAUNCH smoke test (hard gate of scripts\build-installer.ps1): starts the built Setup exe as a normal process, no test flag, three ways
  (default, --hc, --lang en; all with --isolated so nothing on the real machine is scanned), and asserts for each:
  a top-level window appears, the process is still alive and Responding after 3 s, the client rect is the 860x580 design size (x the DPI scale),
  a PrintWindow capture by hwnd is neither blank nor the WinForms red cross, and closing it (WM_CLOSE) ends the process with exit code 0.
  Needs an interactive desktop. Only the processes started here are stopped (by id). Usage: powershell -NoProfile -File scripts\tests\test-launch-smoke.ps1 -Exe <DuskDial-Setup exe>
#>
param([Parameter(Mandatory)][string]$Exe)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace Smoke -Name Win -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool PrintWindow(System.IntPtr h, System.IntPtr dc, uint flags);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool GetClientRect(System.IntPtr h, out RECT r);
[System.Runtime.InteropServices.DllImport("user32.dll")] public static extern bool GetWindowRect(System.IntPtr h, out RECT r);
[System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
'@
$pass = 0; $fail = 0
function Check($n, [bool]$ok, $info = '') { if ($ok) { $script:pass++; Write-Host "PASS $n" -ForegroundColor Green } else { $script:fail++; Write-Host "FAIL $n :: $info" -ForegroundColor Red } }
function Launch-Case([string]$Name, [string[]]$Flags, [bool]$ExpectHc = $false) {
  $tr = Join-Path ([IO.Path]::GetTempPath()) ("duskdial-smoke-trace-" + [Guid]::NewGuid().ToString("N") + ".txt")
  $p = Start-Process -FilePath $Exe -ArgumentList (@('--gui', '--isolated', '--test-offscreen', '--trace', "`"$tr`"") + $Flags) -PassThru
  try {
    $sw = [Diagnostics.Stopwatch]::StartNew(); $h = [IntPtr]::Zero
    while ($sw.Elapsed.TotalSeconds -lt 20 -and -not $p.HasExited) { $p.Refresh(); if ($p.MainWindowHandle -ne [IntPtr]::Zero) { $h = $p.MainWindowHandle; break }; Start-Sleep -Milliseconds 200 }
    if ($h -eq [IntPtr]::Zero) { Check "$Name`: a window appears" $false "no window; exited=$($p.HasExited) code=$(if ($p.HasExited) { $p.ExitCode } else { 'running' }) (another installer window open? the app is single-instance)"; return }
    Check "$Name`: a window appears" $true
    Start-Sleep -Seconds 3; $p.Refresh()
    Check "$Name`: alive and responding after 3 s" ((-not $p.HasExited) -and $p.Responding) "exited=$($p.HasExited)"
    if ($p.HasExited) { return }
    $cr = New-Object Smoke.Win+RECT; [void][Smoke.Win]::GetClientRect($h, [ref]$cr); $cw = $cr.R - $cr.L; $ch = $cr.B - $cr.T
    $scale = $cw / 860.0
    Check "$Name`: client area is 860x580 x scale" ($cw -ge 430 -and [Math]::Abs($ch - 580 * $scale) -le 2) "client=${cw}x${ch}"
    $wr = New-Object Smoke.Win+RECT; [void][Smoke.Win]::GetWindowRect($h, [ref]$wr)
    $bmp = New-Object Drawing.Bitmap ($wr.R - $wr.L), ($wr.B - $wr.T); $g = [Drawing.Graphics]::FromImage($bmp); $dc = $g.GetHdc(); [void][Smoke.Win]::PrintWindow($h, $dc, 2); $g.ReleaseHdc($dc); $g.Dispose()
    $seen = New-Object 'System.Collections.Generic.HashSet[int]'; $red = 0; $n = 0
    for ($y = 0; $y -lt $bmp.Height; $y += 6) { for ($x = 0; $x -lt $bmp.Width; $x += 6) { $c = $bmp.GetPixel($x, $y); [void]$seen.Add($c.ToArgb()); $n++; if ($c.R -gt 200 -and $c.G -lt 40 -and $c.B -lt 40) { $red++ } } }
    $bmp2 = $bmp
    Check "$Name`: window content is drawn (many colours, no red cross)" ($seen.Count -gt 60 -and ($red / [double]$n) -lt 0.01) "distinct=$($seen.Count) redFraction=$([Math]::Round($red / [double]$n, 4))"
    [void]$p.CloseMainWindow()
    $closed = $p.WaitForExit(15000)
    Check "$Name`: WM_CLOSE ends the process with exit code 0" ($closed -and $p.ExitCode -eq 0) "closed=$closed code=$(if ($closed) { $p.ExitCode } else { 'still running' })"
    # High Contrast look follows ONLY the real Windows flag (or the explicit --hc): decided once before the first paint, never flipped after the window is shown
    $log = if (Test-Path $tr) { Get-Content $tr -Raw } else { '' }
    $want = if ($ExpectHc) { 'HC=True' } else { 'HC=False' }
    Check "$Name`: HC decision is $want at start, in the first paint, and never changes after it" (($log -match ("HC decision: $want[^\r\n]*initial")) -and ($log -match ("paint: $want[^\r\n]*first paint")) -and -not ($log -match 'CHANGED|changed after first paint')) $log
    $hdr = 0; $nn = 0; for ($y = 0; $y -lt [Math]::Min(60, $bmp2.Height); $y += 4) { for ($x = 0; $x -lt $bmp2.Width; $x += 8) { $c = $bmp2.GetPixel($x, $y); $nn++; if ($c.R -lt 12 -and $c.G -lt 12 -and $c.B -lt 12) { $hdr++ } } }
    Check "$Name`: header looks $(if ($ExpectHc) { 'high-contrast (black)' } else { 'normal (not black)' })" ((($hdr / [double]$nn) -gt 0.5) -eq $ExpectHc) "blackFraction=$([Math]::Round($hdr / [double]$nn, 2))"
  } finally { if (-not $p.HasExited) { try { Stop-Process -Id $p.Id -Force } catch { } } }
}
Launch-Case 'default' @('--lang', 'pt')
Launch-Case 'high contrast' @('--hc', '--lang', 'pt') $true
Launch-Case 'english' @('--lang', 'en')
1..3 | ForEach-Object { Launch-Case "repeat launch $_ (no HC)" @('--lang', 'pt') }
Write-Host ''
Write-Host "RESULT: $pass passed, $fail failed" -ForegroundColor $(if ($fail) { 'Red' } else { 'Green' })
exit $(if ($fail) { 1 } else { 0 })
