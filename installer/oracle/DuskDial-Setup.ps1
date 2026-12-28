# DuskDial-Setup.ps1 - friendly installer / uninstaller for DuskDial.asi (PT/EN, no admin, no network).
# Works on Windows PowerShell 5.1 and pwsh 7. Saved as UTF-8 WITH BOM so accents survive in 5.1.
# Usage (normally started by the .bat files):
#   powershell -NoProfile -ExecutionPolicy Bypass -File DuskDial-Setup.ps1 -Action Install|Uninstall
# Extras: -Folder <mods folder> -Yes (unattended)  -DryRun (change nothing)  -Lang pt|en  -NoPause
#         -RemoveIni / -RestoreBackup (uninstall, unattended)  -SearchRoot <dirs> (tests: restrict the search)
# It only touches the chosen mods folder: no registry, no startup entries, no downloads, no network.
[CmdletBinding()]
param(
  [ValidateSet('Install', 'Uninstall')][string]$Action = 'Install',
  [string[]]$Folder,
  [switch]$Yes,
  [switch]$DryRun,
  [ValidateSet('auto', 'pt', 'en')][string]$Lang = 'auto',
  [switch]$NoPause,
  [switch]$RemoveIni,
  [switch]$RestoreBackup,
  [string[]]$SearchRoot   # testing/CI: search ONLY these folders (no running-process hint, no drive scan)
)

# ---------------------------------------------------------------------------------------------
# Known ports (data-driven). Proc = regex on the process name (no .exe). Known = fixed locations
# (environment variables allowed). The mods folder is also searched next to / above a running exe.
# Only layouts that were checked on real installs are listed; everything else is found by the
# generic rule "a folder named mods that holds ViceHook.dll or *.asi files".
# ---------------------------------------------------------------------------------------------
$script:Ports = @(
  @{ Name = 'VODKA Continued'; Proc = '^vodka'; Hint = 'vodka'; ModsRel = @('mods'); Known = @() },
  @{ Name = 'Suspect (Victory Suspect)'; Proc = '^(victory-)?suspect|^darner-native'; Hint = 'suspect|victory'; ModsRel = @('mods')
     Known = @('%LOCALAPPDATA%\Suspect\mods', '%LOCALAPPDATA%\VIctorySuspect\mods') }
)

# ----------------------------------------------------------------------------------------------- messages
$script:Msg = @{
  pt = @{
    title = 'DuskDial - velocímetro para GTA VI'
    t_install = 'INSTALAÇÃO'; t_uninstall = 'DESINSTALAÇÃO'
    searching = 'Procurando a pasta do jogo (VODKA, Suspect...)... aguarde alguns segundos.'
    generic = 'Outra pasta de mods'
    tag_running = 'jogo aberto'; tag_nohook = 'sem ViceHook.dll'
    pick_head = 'Encontrei estas opções (a melhor primeiro):'
    pick_none = 'Não encontrei a pasta de mods automaticamente.'
    pick_all = 'T) Instalar em TODAS as pastas acima que têm ViceHook.dll'
    pick_manual = 'M) Escolher a pasta manualmente'
    pick_quit = '0) Sair'
    pick_prompt = 'Digite o número (ou T, M, 0)'
    pick_bad = 'Opção inválida. Tente de novo.'
    picker_desc = 'Selecione a pasta mods do jogo (VODKA, Suspect...), onde fica o arquivo ViceHook.dll'
    type_path = 'Digite o caminho completo da pasta mods'
    not_found = 'A pasta não existe: {0}'
    not_writable = 'Não consigo gravar na pasta: {0}'
    not_writable_hint = 'Escolha outra pasta ou feche programas que a estejam usando. Nada foi alterado.'
    no_hook = 'AVISO: não achei o arquivo ViceHook.dll em: {0}'
    no_hook_hint = 'Provavelmente não é a pasta mods certa; o DuskDial não vai funcionar nela.'
    no_hook_ask = 'Continuar mesmo assim?'
    confirm_one = 'Instalar em {0}?'
    confirm_many = 'Instalar nestas {0} pastas?'
    uconfirm_many = 'Remover o DuskDial destas {0} pastas?'
    src_missing = 'Não encontrei {0} ao lado do instalador.'
    src_missing_hint = 'Extraia TODOS os arquivos do zip para uma pasta (botão direito > Extrair tudo) e rode o instalador de lá. Nada foi alterado.'
    src_bad = 'O arquivo DuskDial.asi não confere com o SHA256SUMS.txt. Instalação cancelada por segurança.'
    src_bad_hint = 'Baixe o zip de novo na página oficial. Nada foi alterado.'
    game_running = 'O jogo parece estar aberto ({0}). Feche o jogo antes de instalar, senão o arquivo fica travado.'
    game_ask = 'Feche o jogo e pressione Enter para tentar de novo, ou digite C para continuar assim mesmo'
    copy_fail = 'Não consegui copiar o DuskDial para: {0}'
    copy_fail_hint = 'O arquivo pode estar em uso (feche o jogo) ou a pasta está protegida. A versão que você já tinha foi mantida.'
    verify_fail = 'A cópia não confere com o original (SHA-256 diferente).'
    nothing_broken = 'Nada foi quebrado: seus arquivos continuam como estavam.'
    restored_prev = 'A versão anterior do DuskDial foi restaurada.'
    step_backup = 'Backup da versão anterior: {0}'
    step_copied = 'DuskDial.asi copiado e verificado (SHA-256 confere).'
    step_ini_new = 'DuskDial.ini criado (configurações padrão).'
    step_ini_kept = 'DuskDial.ini já existia: suas configurações foram mantidas.'
    step_ini_nosrc = 'DuskDial.ini não veio no pacote; o plugin cria um padrão na primeira vez.'
    other_speedo = 'AVISO: possível outro velocímetro/HUD nesta pasta: {0}'
    other_speedo_hint = 'Se aparecerem dois velocímetros no jogo, apague o outro arquivo (o instalador não apaga mods de ninguém).'
    dry_head = '[SIMULAÇÃO] Nada será alterado. O instalador faria:'
    dry_install = '  - copiar DuskDial.asi para {0}'
    dry_backup = '  - guardar backup do DuskDial.asi atual'
    dry_ini = '  - copiar DuskDial.ini (só se ainda não existir)'
    dry_remove = '  - remover {0}'
    done = 'Pronto! DuskDial instalado.'
    done_open = '1) No jogo, aperte Page Up para abrir o painel do velocímetro.'
    done_close = '2) Aperte Esc para fechar o painel.'
    done_where = '3) Arquivos instalados em: {0}'
    done_dry = 'Simulação concluída. Nada foi alterado.'
    cancelled = 'Cancelado. Nada foi alterado.'
    error_head = 'Algo deu errado.'
    press_key = 'Pressione qualquer tecla para fechar esta janela...'
    u_none = 'Não encontrei o DuskDial instalado nas pastas conhecidas.'
    u_none_hint = 'Use M para escolher a pasta manualmente.'
    u_list = 'Estes itens do DuskDial serão removidos de {0}:'
    u_ask_ini = 'Também remover DuskDial.ini (suas configurações)?'
    u_ask_restore = 'Restaurar a versão anterior do DuskDial.asi (backup mais recente) em vez de só remover?'
    u_ask = 'Remover agora?'
    u_removed = 'Removido: {0}'
    u_restored = 'Restaurado a partir de: {0}'
    u_kept_ini = 'DuskDial.ini mantido (suas configurações continuam lá).'
    u_nothing = 'Não há arquivos do DuskDial em {0}.'
    u_done = 'Pronto! DuskDial removido.'
    u_done_restored = 'Pronto! A versão anterior do DuskDial foi restaurada.'
    u_fail = 'Não consegui remover: {0}'
    u_fail_hint = 'Feche o jogo e tente de novo.'
    detail = 'Detalhe técnico: {0}'
    found_one = 'Encontrei {0}.'
    found_where = 'Os mods ficam em: {0}'
    conf = 'Confiança: {0}'
    conf_high = 'alta'; conf_medium = 'média'; conf_low = 'baixa'
    why = 'Por quê: {0}'
    recommended = 'recomendado'
    ask_low = 'Não tenho certeza de qual é a pasta certa. Escolha uma da lista ou indique a pasta manualmente.'
    ev_hook_loaded = 'o ViceHook.dll está carregado por um programa aberto'
    ev_proc = 'o jogo/launcher está aberto'
    ev_reg = 'registro do Windows'
    ev_lnk = 'atalho do Windows'
    ev_launcher = 'pasta de dados do launcher'
    ev_cfg = 'configuração do launcher'
    ev_name = 'nome da pasta'
    ev_gta = 'pasta do GTA VI'
    ev_generic = 'pasta com ViceHook.dll ou plugins .asi'
    ev_here = 'o instalador está nesta pasta'
    found_inside = 'Encontrei a pasta dos mods dentro da pasta escolhida: {0}'
    no_mods_inside = 'Não achei ViceHook.dll nem uma pasta mods dentro de: {0}'
  }
  en = @{
    title = 'DuskDial - speedometer for GTA VI'
    t_install = 'INSTALL'; t_uninstall = 'UNINSTALL'
    searching = 'Looking for your game folder (VODKA, Suspect...)... please wait a few seconds.'
    generic = 'Other mods folder'
    tag_running = 'game running'; tag_nohook = 'no ViceHook.dll'
    pick_head = 'I found these options (best first):'
    pick_none = 'I could not find the mods folder automatically.'
    pick_all = 'A) Install in ALL folders above that have ViceHook.dll'
    pick_manual = 'M) Choose the folder manually'
    pick_quit = '0) Quit'
    pick_prompt = 'Type the number (or A, M, 0)'
    pick_bad = 'Invalid option. Try again.'
    picker_desc = 'Select the game mods folder (VODKA, Suspect...) where the file ViceHook.dll lives'
    type_path = 'Type the full path of the mods folder'
    not_found = 'The folder does not exist: {0}'
    not_writable = 'I cannot write to the folder: {0}'
    not_writable_hint = 'Pick another folder or close programs that are using it. Nothing was changed.'
    no_hook = 'WARNING: I did not find ViceHook.dll in: {0}'
    no_hook_hint = 'This is probably not the right mods folder; DuskDial will not work there.'
    no_hook_ask = 'Continue anyway?'
    confirm_one = 'Install into {0}?'
    confirm_many = 'Install into these {0} folders?'
    uconfirm_many = 'Remove DuskDial from these {0} folders?'
    src_missing = 'I could not find {0} next to the installer.'
    src_missing_hint = 'Extract ALL files of the zip to a folder (right click > Extract all) and run the installer from there. Nothing was changed.'
    src_bad = 'DuskDial.asi does not match SHA256SUMS.txt. Installation cancelled for safety.'
    src_bad_hint = 'Download the zip again from the official page. Nothing was changed.'
    game_running = 'The game seems to be open ({0}). Close the game before installing, otherwise the file is locked.'
    game_ask = 'Close the game and press Enter to try again, or type C to continue anyway'
    copy_fail = 'I could not copy DuskDial to: {0}'
    copy_fail_hint = 'The file may be in use (close the game) or the folder is protected. The version you already had was kept.'
    verify_fail = 'The copy does not match the original (different SHA-256).'
    nothing_broken = 'Nothing was broken: your files are as they were.'
    restored_prev = 'The previous DuskDial version was restored.'
    step_backup = 'Backup of the previous version: {0}'
    step_copied = 'DuskDial.asi copied and verified (SHA-256 matches).'
    step_ini_new = 'DuskDial.ini created (default settings).'
    step_ini_kept = 'DuskDial.ini already existed: your settings were kept.'
    step_ini_nosrc = 'DuskDial.ini was not in the package; the plugin creates a default one on first run.'
    other_speedo = 'WARNING: possible other speedometer/HUD in this folder: {0}'
    other_speedo_hint = 'If you see two speedometers in the game, delete the other file (the installer never deletes anyone''s mods).'
    dry_head = '[DRY RUN] Nothing will be changed. The installer would:'
    dry_install = '  - copy DuskDial.asi to {0}'
    dry_backup = '  - keep a backup of the current DuskDial.asi'
    dry_ini = '  - copy DuskDial.ini (only if it does not exist yet)'
    dry_remove = '  - remove {0}'
    done = 'Done! DuskDial installed.'
    done_open = '1) In the game, press Page Up to open the speedometer panel.'
    done_close = '2) Press Esc to close the panel.'
    done_where = '3) Files installed in: {0}'
    done_dry = 'Dry run finished. Nothing was changed.'
    cancelled = 'Cancelled. Nothing was changed.'
    error_head = 'Something went wrong.'
    press_key = 'Press any key to close this window...'
    u_none = 'I did not find DuskDial installed in the known folders.'
    u_none_hint = 'Use M to choose the folder manually.'
    u_list = 'These DuskDial items will be removed from {0}:'
    u_ask_ini = 'Also remove DuskDial.ini (your settings)?'
    u_ask_restore = 'Restore the previous DuskDial.asi (newest backup) instead of just removing?'
    u_ask = 'Remove now?'
    u_removed = 'Removed: {0}'
    u_restored = 'Restored from: {0}'
    u_kept_ini = 'DuskDial.ini kept (your settings are still there).'
    u_nothing = 'There are no DuskDial files in {0}.'
    u_done = 'Done! DuskDial removed.'
    u_done_restored = 'Done! The previous DuskDial version was restored.'
    u_fail = 'I could not remove: {0}'
    u_fail_hint = 'Close the game and try again.'
    detail = 'Technical detail: {0}'
    found_one = 'I found {0}.'
    found_where = 'The mods go in: {0}'
    conf = 'Confidence: {0}'
    conf_high = 'high'; conf_medium = 'medium'; conf_low = 'low'
    why = 'Why: {0}'
    recommended = 'recommended'
    ask_low = 'I am not sure which folder is right. Pick one from the list or choose the folder manually.'
    ev_hook_loaded = 'ViceHook.dll is loaded by a running program'
    ev_proc = 'the game/launcher is running'
    ev_reg = 'Windows registry'
    ev_lnk = 'Windows shortcut'
    ev_launcher = 'launcher data folder'
    ev_cfg = 'launcher configuration'
    ev_name = 'folder name'
    ev_gta = 'GTA VI folder'
    ev_generic = 'folder with ViceHook.dll or .asi plugins'
    ev_here = 'the installer sits in this folder'
    found_inside = 'I found the mods folder inside the folder you picked: {0}'
    no_mods_inside = 'I found neither ViceHook.dll nor a mods folder inside: {0}'
  }
}

# ----------------------------------------------------------------------------------------------- console helpers
function Get-LangCode {
  if ($Lang -ne 'auto') { return $Lang }
  try { $c = (Get-UICulture).TwoLetterISOLanguageName } catch { $c = 'pt' }
  if ($c -eq 'pt') { 'pt' } else { 'en' }
}
function T([string]$Key, [object[]]$Args2) {
  $s = $script:Msg[$script:L][$Key]
  if ($null -eq $s) { return $Key }
  if ($Args2) { return ($s -f $Args2) }
  $s
}
function Out-Say([string]$Text, [string]$Color) {
  if ($Color) { Write-Host $Text -ForegroundColor $Color } else { Write-Host $Text }
}
function Read-Line([string]$Prompt) {
  # Unattended / redirected input: Read-Host returns $null at end of input -> treat as empty (= default).
  $r = Read-Host $Prompt
  if ($null -eq $r) { $script:InputEnded = $true; return '' }
  $r.Trim()
}
function Read-YesNo([string]$Question, [bool]$DefaultYes) {
  if ($Yes) { return $DefaultYes }
  $hint = if ($script:L -eq 'pt') { if ($DefaultYes) { 'S/n' } else { 's/N' } } else { if ($DefaultYes) { 'Y/n' } else { 'y/N' } }
  for ($i = 0; $i -lt 5; $i++) {
    $a = (Read-Line ('{0} ({1})' -f $Question, $hint)).ToLowerInvariant()
    if ($a -eq '') { return $DefaultYes }
    if ($a -in 's', 'sim', 'y', 'yes') { return $true }
    if ($a -in 'n', 'nao', 'não', 'no') { return $false }
  }
  $DefaultYes
}
function Wait-Key {
  if ($NoPause -or $Yes) { return }
  Write-Host ''
  Write-Host (T 'press_key') -ForegroundColor DarkGray
  try { [void][Console]::ReadKey($true) } catch { [void](Read-Host) }
}

# ----------------------------------------------------------------------------------------------- detection
# Layered, evidence-based, read-only detector. Every source returns EVIDENCE objects
#   @{ Dir; Points; Why (message key); Port }
# Find-Candidates turns evidence into candidates: each evidence Dir (a port root OR a mods folder) is resolved to the
# folder where mods really live (Resolve-ModsLocation), evidence of the same folder is merged, score is capped at 100.
# Weights: ViceHook.dll loaded by a running process 90 | port process 70 | launcher folder (known path) 50 |
#          Windows uninstall/App Paths 45 | shortcut 40 | name pattern / launcher data / game folder / config 25-30 |
#          generic mods folder 15; location bonus: ViceHook.dll there +15, folder named mods +5.
# Confidence: >= 70 high, 40-69 medium, < 40 low.
$script:NameRx = 'vodka|suspect|victory|vice[ _.-]?hook|gta[ _.-]?(6|vi)\b|gta6'
$script:GtaRx = 'gta[ _.-]?6|gta[ _.-]?vi\b'

function Get-NormPath([string]$p) { try { [IO.Path]::GetFullPath($p).TrimEnd('\').ToLowerInvariant() } catch { $p.TrimEnd('\').ToLowerInvariant() } }
function Test-HasHook([string]$Dir) { Test-Path -LiteralPath (Join-Path $Dir 'ViceHook.dll') -PathType Leaf }
function Test-ModsLike([string]$Dir) {
  # A mods folder holds ViceHook.dll and/or *.asi plugins.
  if (-not (Test-Path -LiteralPath $Dir -PathType Container)) { return $false }
  if (Test-HasHook $Dir) { return $true }
  @(Get-ChildItem -LiteralPath $Dir -Filter *.asi -File -ErrorAction SilentlyContinue).Count -gt 0
}
function New-Evidence([string]$Dir, [int]$Points, [string]$Why, [string]$Port) {
  if (-not $Dir) { return }
  $d = $Dir.Trim().Trim('"').TrimEnd('\')
  # drive roots and OS/user-profile roots are never a game folder (config files often mention them)
  if ($d -match '^[A-Za-z]:?$' -or $d -imatch '^[A-Za-z]:\\(windows|users|program files( \(x86\))?|programdata)(\\[^\\]*)?$' -or $d -imatch '\\appdata(\\(local|roaming))?$') { return }
  [pscustomobject]@{ Dir = $Dir.Trim().Trim('"').TrimEnd('\'); Points = $Points; Why = $Why; Port = $Port }
}
function Get-PortOfText([string]$Text) {
  # Port name from a process/folder/product name when it clearly belongs to a known port; else $null (generic).
  foreach ($port in $script:Ports) { if ($Text -match $port.Proc -or $Text -imatch $port.Hint) { return $port.Name } }
  $null
}
function Resolve-ModsLocation([string]$Dir, [int]$Depth = 3) {
  # Where inside $Dir do mods go? Evidence-based, never assumes "mods":
  #  1) $Dir itself has ViceHook.dll or *.asi  2) subfolders (<= $Depth levels) holding ViceHook.dll / *.asi plugins or
  #  named mods, best scored (ViceHook +40, named mods +20, other .asi +10; "versions" engine copies and backups skipped).
  # Returns @{ Mods; HasHook; Score } or $null when nothing plausible exists.
  if (-not $Dir -or -not (Test-Path -LiteralPath $Dir -PathType Container)) { return $null }
  $best = $null
  $queue = New-Object System.Collections.Queue; $queue.Enqueue(@($Dir, 0)); $n = 0
  while ($queue.Count -gt 0 -and $n -lt 400) {
    $it = $queue.Dequeue(); $d = $it[0]; $lvl = $it[1]; $n++
    $hook = Test-HasHook $d
    $asi = @(Get-ChildItem -LiteralPath $d -Filter *.asi -File -ErrorAction SilentlyContinue).Count
    $isMods = ((Split-Path -Leaf $d) -ieq 'mods')
    if ($hook -or $asi -gt 0 -or ($isMods -and $lvl -gt 0)) {
      $sc = 0
      if ($hook) { $sc += 40 }
      if ($isMods) { $sc += 20 }
      if ($asi -gt 0) { $sc += 10 }
      if ($d -imatch '\\versions\\') { $sc = -999 }   # engine copies per game version (ViceHook.dll beside the exe) are not the mods folder
      $sc -= 3 * $lvl   # closer to the chosen folder wins ties
      if ($sc -gt 0 -and (-not $best -or $sc -gt $best.Score)) { $best = @{ Mods = $d; HasHook = $hook; Score = $sc } }
    }
    if ($lvl -lt $Depth -and -not $isMods) {   # plugin data folders under mods are not mods folders
      foreach ($sub in @(Get-ChildItem -LiteralPath $d -Directory -ErrorAction SilentlyContinue)) {
        if ($sub.Name -imatch 'backup|\.bak$|^(versions|cache|logs|d3d12|streamline|dlss.*|xess|fsr|shader-replace|linux|licenses|webview)$') { continue }
        if ($sub.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
        $queue.Enqueue(@($sub.FullName, ($lvl + 1)))
      }
    }
  }
  $best
}

# --- evidence sources --------------------------------------------------------------------------------------------
function Get-PortProcesses {
  # Running processes of known ports. Path may be unreadable (access denied): then it is $null.
  $out = @()
  foreach ($p in (Get-Process -ErrorAction SilentlyContinue)) {
    foreach ($port in $script:Ports) {
      if ($p.Name -match $port.Proc) {
        $path = $null
        try { $path = $p.Path } catch { $path = $null }
        $out += [pscustomobject]@{ Port = $port.Name; Name = $p.Name; Path = $path; Id = $p.Id; IsLauncher = ($p.Name -match 'launcher') }
        break
      }
    }
  }
  $out
}
function Get-EvidenceProcesses([int]$BudgetSec = 6) {
  # (A) known port processes -> mods folder next to / above the exe; any process that loaded ViceHook.dll -> that folder.
  $sw = [Diagnostics.Stopwatch]::StartNew()
  foreach ($pr in (Get-PortProcesses)) {
    if ($pr.Path) { New-Evidence (Split-Path -Parent $pr.Path) 70 'ev_proc' $pr.Port; New-Evidence (Split-Path -Parent (Split-Path -Parent $pr.Path)) 70 'ev_proc' $pr.Port }
  }
  foreach ($p in (Get-Process -ErrorAction SilentlyContinue)) {
    if ($sw.Elapsed.TotalSeconds -gt $BudgetSec) { break }
    if ($p.Id -le 4) { continue }
    try {
      foreach ($mod in $p.Modules) {
        if ($mod.ModuleName -ieq 'ViceHook.dll') { New-Evidence (Split-Path -Parent $mod.FileName) 90 'ev_hook_loaded' (Get-PortOfText $p.Name); break }
      }
    } catch { }   # access denied / 32-64 bit mismatch: skip quietly
  }
}
function Get-EvidenceRegistry([string[]]$UninstallKeys, [string[]]$AppPathKeys) {
  # (B) Windows uninstall entries and App Paths whose name looks like a port. Read-only.
  if (-not $UninstallKeys) { $UninstallKeys = @('HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall', 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall', 'HKLM:\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall') }
  if (-not $AppPathKeys) { $AppPathKeys = @('HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths', 'HKLM:\Software\Microsoft\Windows\CurrentVersion\App Paths') }
  foreach ($k in $UninstallKeys) {
    foreach ($sub in @(Get-ChildItem -LiteralPath $k -ErrorAction SilentlyContinue)) {
      try {
        $v = Get-ItemProperty -LiteralPath $sub.PSPath -ErrorAction Stop
        if (("$($v.DisplayName)" -notmatch $script:NameRx) -and ($sub.PSChildName -notmatch $script:NameRx)) { continue }
        $port = Get-PortOfText "$($v.DisplayName) $($sub.PSChildName)"
        if ($v.InstallLocation) { New-Evidence "$($v.InstallLocation)" 45 'ev_reg' $port }
        if ($v.DisplayIcon) { $ico = ("$($v.DisplayIcon)" -replace ',\s*-?\d+$', '').Trim('"'); if ($ico) { New-Evidence (Split-Path -Parent $ico) 45 'ev_reg' $port } }
      } catch { }
    }
  }
  foreach ($k in $AppPathKeys) {
    foreach ($sub in @(Get-ChildItem -LiteralPath $k -ErrorAction SilentlyContinue)) {
      try {
        $exe = "$((Get-Item -LiteralPath $sub.PSPath).GetValue(''))".Trim('"')
        if (($sub.PSChildName -match $script:NameRx) -or ($exe -match $script:NameRx)) { if ($exe) { New-Evidence (Split-Path -Parent $exe) 45 'ev_reg' (Get-PortOfText $exe) } }
      } catch { }
    }
  }
}
function Get-EvidenceShortcuts([string[]]$Dirs, [int]$MaxFiles = 400) {
  # (B) .lnk shortcuts (Start menu, Desktop, Recent) pointing at a port: target folder + "start in" folder.
  if (-not $Dirs) {
    $Dirs = @([Environment]::GetFolderPath('Programs'), [Environment]::GetFolderPath('CommonPrograms'), [Environment]::GetFolderPath('Desktop'),
      [Environment]::GetFolderPath('CommonDesktopDirectory'), [Environment]::GetFolderPath('Recent')) | Where-Object { $_ }
  }
  $sh = $null; try { $sh = New-Object -ComObject WScript.Shell } catch { return }
  $n = 0
  foreach ($d in $Dirs) {
    if (-not (Test-Path -LiteralPath $d -PathType Container)) { continue }
    foreach ($f in @(Get-ChildItem -LiteralPath $d -Filter *.lnk -File -Recurse -Depth 2 -ErrorAction SilentlyContinue)) {
      if ($n++ -ge $MaxFiles) { return }
      try {
        $l = $sh.CreateShortcut($f.FullName)
        $t = "$($l.TargetPath)"; $w = "$($l.WorkingDirectory)"
        if (($f.BaseName -notmatch $script:NameRx) -and ($t -notmatch $script:NameRx) -and ($t -notmatch 'ViceHook\.dll$|\.asi$')) { continue }
        $port = Get-PortOfText "$($f.BaseName) $t"
        if ($t) { New-Evidence (Split-Path -Parent $t) 40 'ev_lnk' $port }
        if ($w) { New-Evidence $w 40 'ev_lnk' $port }
      } catch { }
    }
  }
}
function Get-ConfigPaths([string]$Dir, [int]$Max = 30) {
  # Path-looking strings inside small launcher config files (json/toml/ini/cfg/txt); read-only, bounded.
  $found = New-Object System.Collections.ArrayList
  foreach ($f in @(Get-ChildItem -LiteralPath $Dir -File -Include *.json, *.toml, *.ini, *.cfg, *.txt -Recurse -Depth 1 -ErrorAction SilentlyContinue | Where-Object { $_.Length -lt 256KB } | Select-Object -First 25)) {
    try { $txt = [IO.File]::ReadAllText($f.FullName) -replace '\\\\', '\' } catch { continue }
    foreach ($m in [regex]::Matches($txt, '[A-Za-z]:\\[^"''<>|*?\r\n]{3,200}')) {
      $p = $m.Value.Trim().TrimEnd('\', ',', ';')
      for ($i = 0; $i -lt 6 -and $p -and -not (Test-Path -LiteralPath $p); $i++) { $p = Split-Path -Parent $p }   # walk up to an existing folder
      if ($p -and (Test-Path -LiteralPath $p) -and (Split-Path -Parent $p)) {
        if (Test-Path -LiteralPath $p -PathType Leaf) { $p = Split-Path -Parent $p }
        [void]$found.Add($p)
      }
      if ($found.Count -ge $Max) { return @($found | Select-Object -Unique) }
    }
  }
  @($found | Select-Object -Unique)
}
function Get-EvidenceLauncherData([string[]]$DataRoots) {
  # (B) launcher folders: known per-port locations + any %LOCALAPPDATA%/%APPDATA% folder named like a port; their configs may name the install.
  foreach ($port in $script:Ports) {
    foreach ($k in $port.Known) {
      $p = [Environment]::ExpandEnvironmentVariables($k)
      if (Test-Path -LiteralPath $p -PathType Container) { New-Evidence $p 50 'ev_launcher' $port.Name }
    }
  }
  if (-not $DataRoots) { $DataRoots = @($env:LOCALAPPDATA, $env:APPDATA) | Where-Object { $_ } }
  foreach ($r in $DataRoots) {
    if (-not (Test-Path -LiteralPath $r -PathType Container)) { continue }
    foreach ($d in @(Get-ChildItem -LiteralPath $r -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -imatch $script:NameRx })) {
      $port = Get-PortOfText $d.Name
      New-Evidence $d.FullName 30 'ev_launcher' $port
      foreach ($cp in (Get-ConfigPaths $d.FullName)) { New-Evidence $cp 30 'ev_cfg' $port }
    }
  }
}
function Find-ScanHits([int]$TimeoutSec = 20, [string[]]$StartDirs) {
  # (C)(D)(E) bounded breadth-first scan on FIXED drives (network drives never): folders named like a port or like the
  # GTA VI game folder, and any folder named "mods" that looks like one. Backups, system and engine folders are skipped.
  $sw = [Diagnostics.Stopwatch]::StartNew()
  $hits = New-Object System.Collections.ArrayList
  $seen = New-Object 'System.Collections.Generic.HashSet[string]'
  $roots = New-Object System.Collections.ArrayList   # @(path, depth)
  if ($StartDirs) { foreach ($s in $StartDirs) { [void]$roots.Add(@($s, 6)) } } else {
    $drives = @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady })
    foreach ($dr in $drives) { foreach ($n in 'Games', 'Jogos', 'Game', 'Gaming') { [void]$roots.Add(@((Join-Path $dr.RootDirectory.FullName $n), 6)) } }
    foreach ($e in @(
        @([Environment]::GetFolderPath('MyDocuments'), 4), @([Environment]::GetFolderPath('Desktop'), 4),
        @((Join-Path $env:USERPROFILE 'Downloads'), 4), @($env:ProgramFiles, 3), @(${env:ProgramFiles(x86)}, 3),
        @($env:LOCALAPPDATA, 2), @($env:APPDATA, 2))) { if ($e[0]) { [void]$roots.Add($e) } }
    foreach ($dr in $drives) { [void]$roots.Add(@($dr.RootDirectory.FullName, 3)) }
  }
  $skip = '^(windows|\$recycle\.bin|system volume information|node_modules|\.git|cache|logs|d3d12|streamline|dlss.*|xess|fsr|shader-replace|linux|licenses|webview|native)$'
  foreach ($root in $roots) {
    $queue = New-Object System.Collections.Queue
    if (Test-Path -LiteralPath $root[0] -PathType Container) { $queue.Enqueue(@($root[0], 0)) }
    while ($queue.Count -gt 0) {
      if ($sw.Elapsed.TotalSeconds -gt $TimeoutSec) { return $hits }
      $item = $queue.Dequeue(); $dir = $item[0]; $depth = $item[1]
      if (-not $seen.Add((Get-NormPath $dir))) { continue }
      $leaf = Split-Path -Leaf $dir
      if ($leaf -ieq 'mods') { if (Test-ModsLike $dir) { [void]$hits.Add([pscustomobject]@{ Dir = $dir; Kind = 'mods' }) }; continue }
      if ($depth -gt 0 -and $leaf -imatch $script:GtaRx) { [void]$hits.Add([pscustomobject]@{ Dir = $dir; Kind = 'gta' }) }
      elseif ($depth -gt 0 -and $leaf -imatch $script:NameRx) { [void]$hits.Add([pscustomobject]@{ Dir = $dir; Kind = 'port' }) }
      if ($depth -ge $root[1]) { continue }
      try {
        foreach ($sub in [IO.Directory]::EnumerateDirectories($dir)) {
          $name = Split-Path -Leaf $sub
          if ($name -imatch $skip -or $name -imatch 'backup|\.bak$') { continue }
          try { if (([IO.File]::GetAttributes($sub) -band [IO.FileAttributes]::ReparsePoint) -ne 0) { continue } } catch { continue }
          $queue.Enqueue(@($sub, ($depth + 1)))
        }
      } catch { }
    }
  }
  $hits
}
function Get-EvidenceScan([int]$TimeoutSec = 20, [string[]]$StartDirs) {
  foreach ($h in (Find-ScanHits $TimeoutSec $StartDirs)) {
    switch ($h.Kind) {
      'mods' { New-Evidence $h.Dir 15 'ev_generic' (Get-PortOfText $h.Dir) }
      'port' { New-Evidence $h.Dir 30 'ev_name' (Get-PortOfText (Split-Path -Leaf $h.Dir)) }
      'gta' { New-Evidence $h.Dir 25 'ev_gta' $null }
    }
  }
}

# --- evidence -> candidates --------------------------------------------------------------------------------------
function Get-Confidence([int]$Score) { if ($Score -ge 70) { 'high' } elseif ($Score -ge 40) { 'medium' } else { 'low' } }
function Merge-Evidence($Evidence) {
  # Resolve each evidence dir to the mods location, merge by that folder. Returns candidates sorted best first.
  $by = @{}; $cache = @{}
  foreach ($e in $Evidence) {
    if (-not $e -or -not $e.Dir) { continue }
    $k = Get-NormPath $e.Dir
    if (-not $cache.ContainsKey($k)) { $cache[$k] = Resolve-ModsLocation $e.Dir }
    $loc = $cache[$k]; if (-not $loc) { continue }
    $mk = Get-NormPath $loc.Mods
    if (-not $by.ContainsKey($mk)) { $by[$mk] = [pscustomobject]@{ Port = $null; Path = $loc.Mods.TrimEnd('\'); HasHook = $loc.HasHook; ByWhy = @{}; Why = @(); Tags = @(); Root = $e.Dir; Score = 0; Confidence = 'low' } }
    $c = $by[$mk]
    if (-not $c.Port -and $e.Port) { $c.Port = $e.Port }
    if (-not $c.ByWhy.ContainsKey($e.Why) -or $c.ByWhy[$e.Why] -lt $e.Points) { $c.ByWhy[$e.Why] = $e.Points }   # same kind of evidence counts once
    if ($c.Why -notcontains $e.Why) { $c.Why += $e.Why }
    if ($e.Why -in 'ev_proc', 'ev_hook_loaded') { $c.Tags = @('running') }
  }
  foreach ($c in $by.Values) {
    $pts = @($c.ByWhy.Values | Sort-Object -Descending)
    $rest = 0; foreach ($x in ($pts | Select-Object -Skip 1)) { $rest += $x }
    $s = $pts[0] + [math]::Floor($rest * 0.3)
    if ($c.HasHook) { $s += 15 }
    if ((Split-Path -Leaf $c.Path) -ieq 'mods') { $s += 5 }
    $c.Score = [int][math]::Min(100, $s); $c.Confidence = Get-Confidence $c.Score
  }
  @($by.Values | Sort-Object @{ e = { -$_.Score } }, Path)
}
function Find-Candidates([switch]$SkipScan) {
  # Layers A-E. -SearchRoot (tests/CI) restricts the search to those folders: no processes, registry, shortcuts or drives.
  $ev = New-Object System.Collections.ArrayList
  $add = { param($items) foreach ($i in @($items)) { if ($i) { [void]$ev.Add($i) } } }
  if (-not $SearchRoot) { & $add (Get-EvidenceProcesses); & $add (Get-EvidenceRegistry); & $add (Get-EvidenceShortcuts) }
  & $add (Get-EvidenceLauncherData)
  $here = $PSScriptRoot   # the folder this script sits in (someone dropped it next to ViceHook.dll)
  if ($here -and (((Split-Path -Leaf $here) -ieq 'mods') -or (Test-HasHook $here))) { & $add (New-Evidence $here 60 'ev_here' (Get-PortOfText $here)) }
  if (-not $SkipScan) { & $add (Get-EvidenceScan 20 $SearchRoot) }
  Merge-Evidence $ev
}
function Get-RunningGames {
  # Game processes (not launchers) of known ports: the .asi is locked while they run.
  @(Get-PortProcesses | Where-Object { -not $_.IsLauncher })
}

# ----------------------------------------------------------------------------------------------- folder selection / validation
function Show-FolderPicker {
  try {
    Add-Type -AssemblyName System.Windows.Forms -ErrorAction Stop
    $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
    $dlg.Description = (T 'picker_desc'); $dlg.ShowNewFolderButton = $false
    if ($dlg.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) { return $dlg.SelectedPath }
    return $null
  } catch {
    $p = Read-Line (T 'type_path')
    return $(if ($p) { $p.Trim('"') } else { $null })
  }
}
function Resolve-ModsInput([string]$Dir, [switch]$Quiet) {
  # The user may pick the mods folder itself (accepted as is) or the port/game root: then the smart location detector
  # finds where the mods really live inside it (ViceHook.dll / .asi plugins / a mods subfolder).
  if (-not $Dir) { return $Dir }
  $d = $Dir.Trim().Trim('"').TrimEnd('\')
  if (-not (Test-Path -LiteralPath $d -PathType Container)) { return $d }
  if (Test-HasHook $d) { return $d }
  $loc = Resolve-ModsLocation $d
  if ($loc -and $loc.Mods -and ((Get-NormPath $loc.Mods) -ne (Get-NormPath $d))) {
    if (-not $Quiet) { Out-Say (T 'found_inside' @($loc.Mods)) Cyan }
    return $loc.Mods
  }
  if (-not $loc -and -not $Quiet) { Out-Say (T 'no_mods_inside' @($d)) Yellow }
  $d
}
function Show-Candidate($c) {
  $label = if ($c.Port) { $c.Port } else { T 'generic' }
  Out-Say (T 'found_one' @($label)) White
  Out-Say ('  ' + (T 'found_where' @($c.Path))) Gray
  $why = (($c.Why | ForEach-Object { T $_ }) -join '; ')
  Out-Say ('  ' + (T 'conf' @((T ('conf_' + $c.Confidence)))) + ' (' + $c.Score + '/100). ' + (T 'why' @($why))) DarkGray
}
function Select-Targets {
  # Auto-selects when one clear, high-confidence game exists; otherwise lists candidates (best first). Returns paths or $null.
  Out-Say (T 'searching') Cyan
  $cands = @(Find-Candidates)
  $usable = @($cands | Where-Object { $_.HasHook -and $_.Score -ge 40 })
  if ($cands.Count -ge 1 -and $cands[0].HasHook -and $cands[0].Confidence -eq 'high' -and $usable.Count -eq 1) {
    Show-Candidate $cands[0]   # confirmation before copying comes later
    return @($cands[0].Path)
  }
  for ($try = 0; $try -lt 10; $try++) {
    Write-Host ''
    if ($cands.Count -eq 0) { Out-Say (T 'pick_none') Yellow }
    else {
      Out-Say (T 'pick_head') White
      if ($usable.Count -eq 0) { Out-Say (T 'ask_low') Yellow }
    }
    for ($i = 0; $i -lt $cands.Count; $i++) {
      $c = $cands[$i]; $label = if ($c.Port) { $c.Port } else { T 'generic' }
      $tags = @(); if ($c.Tags -contains 'running') { $tags += (T 'tag_running') }; if (-not $c.HasHook) { $tags += (T 'tag_nohook') }
      $tags += (T 'conf' @((T ('conf_' + $c.Confidence))))
      if ($i -eq 0 -and $c.Score -ge 40) { $tags += (T 'recommended') }
      Out-Say ('  {0}) {1}  [{2}]' -f ($i + 1), $label, ($tags -join ', ')) White
      Out-Say ('      ' + $c.Path) Gray
    }
    if ($usable.Count -gt 1) { Out-Say ('  ' + (T 'pick_all')) White }
    Out-Say ('  ' + (T 'pick_manual')) White
    Out-Say ('  ' + (T 'pick_quit')) White
    $ans = (Read-Line (T 'pick_prompt')).ToLowerInvariant()
    if ($script:InputEnded -or $ans -in '0', 'q', 'x') { return $null }
    if ($ans -eq 'm') { $p = Show-FolderPicker; if ($p) { return @($p) } else { continue } }
    if ($ans -in 't', 'a' -and $usable.Count -gt 1) { return @($usable | ForEach-Object { $_.Path }) }   # ALL = every usable game with ViceHook.dll
    $nums = @($ans -split '[,; ]+' | Where-Object { $_ -ne '' })
    $ok = $nums.Count -gt 0
    $chosen = @()
    foreach ($n in $nums) {
      $idx = 0
      if ([int]::TryParse($n, [ref]$idx) -and $idx -ge 1 -and $idx -le $cands.Count) { $chosen += $cands[$idx - 1].Path } else { $ok = $false }
    }
    if ($ok) { return $chosen }
    Out-Say (T 'pick_bad') Yellow
  }
  $null
}
function Test-Writable([string]$Dir) {
  if ($DryRun) { return $true }   # a dry run must not even create a probe file
  $probe = Join-Path $Dir ('.duskdial-write-test-' + [guid]::NewGuid().ToString('N'))
  try { [IO.File]::WriteAllText($probe, 'x'); Remove-Item -LiteralPath $probe -Force; $true } catch { $false }
}
function Confirm-Targets([string[]]$Dirs, [bool]$CheckHook) {
  # Validates every folder. Returns the cleaned list, or $null when a folder was refused (caller may re-select).
  $ok = @()
  foreach ($d0 in $Dirs) {
    $d = Resolve-ModsInput $d0
    if (-not (Test-Path -LiteralPath $d -PathType Container)) { Out-Say (T 'not_found' @($d)) Red; return $null }
    if (-not (Test-Writable $d)) { Out-Say (T 'not_writable' @($d)) Red; Out-Say (T 'not_writable_hint') Yellow; return $null }
    if ($CheckHook -and -not (Test-Path -LiteralPath (Join-Path $d 'ViceHook.dll') -PathType Leaf)) {
      Out-Say (T 'no_hook' @($d)) Yellow; Out-Say (T 'no_hook_hint') Yellow
      if (-not (Read-YesNo (T 'no_hook_ask') $Yes.IsPresent)) { return $null }
    }
    $ok += $d
  }
  $ok
}

# ----------------------------------------------------------------------------------------------- install
function Get-Sha256([string]$Path) {
  # .NET directly (no dependency on the Utility module, which breaks when PSModulePath is inherited from pwsh 7)
  $sha = [Security.Cryptography.SHA256]::Create()
  try { $fs = [IO.File]::OpenRead($Path); try { ([BitConverter]::ToString($sha.ComputeHash($fs)) -replace '-', '').ToLowerInvariant() } finally { $fs.Dispose() } } finally { $sha.Dispose() }
}
function Get-ManifestHash([string]$ManifestPath, [string]$FileName) {
  # SHA256SUMS.txt format: "<hex64>  <name>" (sha256sum style; "*name" allowed). $null when no line for the file.
  if (-not (Test-Path -LiteralPath $ManifestPath -PathType Leaf)) { return $null }
  foreach ($line in (Get-Content -LiteralPath $ManifestPath)) {
    if ($line -match '^\s*([0-9a-fA-F]{64})\s+\*?(.+?)\s*$' -and $Matches[2] -ieq $FileName) { return $Matches[1].ToLowerInvariant() }
  }
  $null
}
function Get-OtherSpeedometers([string]$Dir) {
  @(Get-ChildItem -LiteralPath $Dir -Filter *.asi -File -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -inotlike 'DuskDial*' -and $_.Name -imatch 'speed|velocim|tacho|gauge|dash|hud|odometer|kmh|mph' } |
    ForEach-Object { $_.Name })
}
function Remove-OldBackups([string]$Dir, [int]$Keep = 3) {
  # Only our own timestamped backups are pruned (DuskDial-yyyyMMdd-HHmmss.asi.bak); newest $Keep stay.
  $baks = @(Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^DuskDial-\d{8}-\d{6}\.asi\.bak$' } | Sort-Object Name -Descending)
  if ($baks.Count -gt $Keep) { $baks | Select-Object -Skip $Keep | ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force -ErrorAction SilentlyContinue } }
}
function Install-ToFolder([string]$Dir, [string]$SrcAsi, [string]$SrcIni, [string]$SrcHash) {
  # Returns @{ Ok; Error; Hint; Backup; Restored }. On failure the previous DuskDial.asi is untouched/restored.
  $res = @{ Ok = $false; Error = $null; Hint = $null; Backup = $null; Restored = $false }
  $target = Join-Path $Dir 'DuskDial.asi'; $tmp = $target + '.new'; $iniT = Join-Path $Dir 'DuskDial.ini'
  if ($DryRun) {
    Out-Say (T 'dry_install' @($Dir)) Cyan
    if (Test-Path -LiteralPath $target) { Out-Say (T 'dry_backup') Cyan }
    Out-Say (T 'dry_ini') Cyan
    $res.Ok = $true; return $res
  }
  $bak = $null; $swapped = $false
  try {
    Copy-Item -LiteralPath $SrcAsi -Destination $tmp -Force -ErrorAction Stop
    if ((Get-Sha256 $tmp) -ne $SrcHash) { throw (T 'verify_fail') }
    if (Test-Path -LiteralPath $target) {
      $bak = Join-Path $Dir ('DuskDial-{0}.asi.bak' -f (Get-Date -Format 'yyyyMMdd-HHmmss'))
      if (Test-Path -LiteralPath $bak) { Start-Sleep -Seconds 1; $bak = Join-Path $Dir ('DuskDial-{0}.asi.bak' -f (Get-Date -Format 'yyyyMMdd-HHmmss')) }
      Copy-Item -LiteralPath $target -Destination $bak -ErrorAction Stop
    }
    Move-Item -LiteralPath $tmp -Destination $target -Force -ErrorAction Stop   # atomic-ish replace on the same volume
    $swapped = $true
    if ((Get-Sha256 $target) -ne $SrcHash) { throw (T 'verify_fail') }
    $res.Backup = $bak
    Out-Say (T 'step_copied') Green
    if ($bak) { Out-Say (T 'step_backup' @((Split-Path -Leaf $bak))) Gray }
    # settings: only create when missing, never overwrite
    if (Test-Path -LiteralPath $iniT) { Out-Say (T 'step_ini_kept') Gray }
    elseif ($SrcIni -and (Test-Path -LiteralPath $SrcIni)) { Copy-Item -LiteralPath $SrcIni -Destination $iniT -ErrorAction Stop; Out-Say (T 'step_ini_new') Gray }
    else { Out-Say (T 'step_ini_nosrc') Gray }
    # Mark-of-the-Web from the downloaded zip
    foreach ($f in $target, $iniT) { if (Test-Path -LiteralPath $f) { try { Unblock-File -LiteralPath $f -ErrorAction SilentlyContinue } catch { } } }
    Remove-OldBackups $Dir 3
    $res.Ok = $true
  } catch {
    $res.Error = $_.Exception.Message
    $res.Hint = (T 'copy_fail_hint')
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue }
    if ($swapped -and $bak -and (Test-Path -LiteralPath $bak)) {
      try { Copy-Item -LiteralPath $bak -Destination $target -Force -ErrorAction Stop; $res.Restored = $true } catch { }
    }
    if (-not $swapped -and $bak -and (Test-Path -LiteralPath $bak)) { Remove-Item -LiteralPath $bak -Force -ErrorAction SilentlyContinue }   # backup of a swap that never happened
  }
  $res
}

# ----------------------------------------------------------------------------------------------- uninstall
function Get-UninstallItems([string]$Dir) {
  # Everything DuskDial may leave in the mods folder (README list + the in-game updater's own folders).
  $items = @()
  foreach ($n in 'DuskDial.asi', 'DuskDial.asi.new', 'DuskDial.asi.bak', 'DuskDial.default.ini', 'DuskDial.update', 'DuskDial.backup') {
    $p = Join-Path $Dir $n; if (Test-Path -LiteralPath $p) { $items += $p }
  }
  foreach ($f in @(Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue)) {
    if ($f.Name -match '^DuskDial-\d{8}-\d{6}\.asi\.bak$' -or $f.Name -like 'DuskDial.asi.old*') { $items += $f.FullName }
  }
  @($items | Select-Object -Unique)
}
function Get-NewestBackup([string]$Dir) {
  $c = @(Get-ChildItem -LiteralPath $Dir -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '^DuskDial-\d{8}-\d{6}\.asi\.bak$' } | Sort-Object Name -Descending)
  if ($c.Count) { return $c[0].FullName }
  $legacy = Join-Path $Dir 'DuskDial.asi.bak'
  if (Test-Path -LiteralPath $legacy) { return $legacy }
  $null
}
function Uninstall-FromFolder([string]$Dir, [bool]$AlsoIni, [bool]$Restore) {
  # Returns @{ Ok; Removed = @(); Error }.
  $res = @{ Ok = $true; Removed = @(); Error = $null; Restored = $null }
  $bak = if ($Restore) { Get-NewestBackup $Dir } else { $null }
  $items = @(Get-UninstallItems $Dir)
  if ($AlsoIni -and (Test-Path -LiteralPath (Join-Path $Dir 'DuskDial.ini'))) { $items += (Join-Path $Dir 'DuskDial.ini') }
  foreach ($p in $items) {
    if ($DryRun) { Out-Say (T 'dry_remove' @($p)) Cyan; continue }
    try {
      if ($bak -and ($p -ieq (Join-Path $Dir 'DuskDial.asi'))) {
        Copy-Item -LiteralPath $bak -Destination $p -Force -ErrorAction Stop   # restore instead of removing
        $res.Restored = $bak; continue
      }
      Remove-Item -LiteralPath $p -Recurse -Force -ErrorAction Stop
      $res.Removed += $p
    } catch { $res.Ok = $false; $res.Error = $p + ' - ' + $_.Exception.Message; break }
  }
  # with a restore the backup the file came from is consumed too
  $res
}

# ----------------------------------------------------------------------------------------------- flows
function Get-Targets([bool]$CheckHook) {
  # Explicit -Folder, or detection + choice. Returns validated folder list or $null (cancel).
  if ($Folder) { return (Confirm-Targets $Folder $CheckHook) }
  for ($round = 0; $round -lt 5; $round++) {
    $t = Select-Targets
    if (-not $t) { return $null }
    $v = Confirm-Targets $t $CheckHook
    if ($v) { return $v }
  }
  $null
}
function Invoke-Install {
  $srcAsi = Join-Path $PSScriptRoot 'DuskDial.asi'
  $srcIni = Join-Path $PSScriptRoot 'DuskDial.ini'
  if (-not (Test-Path -LiteralPath $srcAsi -PathType Leaf)) {
    Out-Say (T 'src_missing' @('DuskDial.asi')) Red; Out-Say (T 'src_missing_hint') Yellow; return 1
  }
  $srcHash = Get-Sha256 $srcAsi
  $man = Get-ManifestHash (Join-Path $PSScriptRoot 'SHA256SUMS.txt') 'DuskDial.asi'
  if ($man -and $man -ne $srcHash) { Out-Say (T 'src_bad') Red; Out-Say (T 'src_bad_hint') Yellow; return 1 }

  $targets = Get-Targets $true
  if (-not $targets) { Out-Say (T 'cancelled') Yellow; return 2 }

  # game running -> .asi locked
  if (-not $DryRun) {
    for ($i = 0; $i -lt 20; $i++) {
      $run = @(Get-RunningGames)
      if ($run.Count -eq 0) { break }
      Out-Say (T 'game_running' @((($run | ForEach-Object { $_.Name } | Select-Object -Unique) -join ', '))) Yellow
      if ($Yes) { break }
      $a = (Read-Line (T 'game_ask')).ToLowerInvariant()
      if ($a -eq 'c' -or $script:InputEnded) { break }   # end of piped input: do not loop forever
    }
  }
  # final confirmation (default yes)
  $q = if ($targets.Count -eq 1) { T 'confirm_one' @($targets[0]) } else { Write-Host ''; $targets | ForEach-Object { Out-Say ('  - ' + $_) White }; T 'confirm_many' @($targets.Count) }
  if ($DryRun) { Out-Say (T 'dry_head') Cyan }
  if (-not (Read-YesNo $q $true)) { Out-Say (T 'cancelled') Yellow; return 2 }

  $failed = $false; $okDirs = @()
  foreach ($d in $targets) {
    foreach ($o in (Get-OtherSpeedometers $d)) { Out-Say (T 'other_speedo' @($o)) Yellow; Out-Say (T 'other_speedo_hint') Yellow }
    $r = Install-ToFolder $d $srcAsi $srcIni $srcHash
    if ($r.Ok) { $okDirs += $d }
    else {
      $failed = $true
      Out-Say (T 'copy_fail' @($d)) Red; Out-Say $r.Hint Yellow
      if ($r.Restored) { $wasRestored = $true; Out-Say (T 'restored_prev') Yellow }
      Out-Say (T 'nothing_broken') Yellow; Out-Say (T 'detail' @($r.Error)) DarkGray
    }
  }
  if ($DryRun) { Write-Host ''; Out-Say (T 'done_dry') Green; return 0 }
  if ($okDirs.Count -gt 0) {
    Write-Host ''
    Out-Say (T 'done') Green
    Out-Say (T 'done_open') White; Out-Say (T 'done_close') White; Out-Say (T 'done_where' @(($okDirs -join '; '))) White
  }
  if ($failed) { return 1 }
  0
}
function Invoke-Uninstall {
  # Candidates that actually hold DuskDial files (unless -Folder was given).
  if ($Folder) { $targets = Confirm-Targets $Folder $false }
  else {
    Out-Say (T 'searching') Cyan
    $found = @(Find-Candidates | Where-Object { @(Get-UninstallItems $_.Path).Count -gt 0 })
    if ($found.Count -eq 0) {
      Out-Say (T 'u_none') Yellow; Out-Say (T 'u_none_hint') Yellow
      $p = if ($Yes) { $null } else { Show-FolderPicker }
      $targets = if ($p) { Confirm-Targets @($p) $false } else { $null }
    } elseif ($found.Count -eq 1) { $targets = @($found[0].Path) }
    else {
      for ($try = 0; $try -lt 10 -and -not $targets; $try++) {
        Write-Host ''; Out-Say (T 'pick_head') White
        for ($i = 0; $i -lt $found.Count; $i++) { Out-Say ('  {0}) {1}' -f ($i + 1), $(if ($found[$i].Port) { $found[$i].Port } else { T 'generic' })) White; Out-Say ('      ' + $found[$i].Path) Gray }
        Out-Say ('  ' + (T 'pick_all')) White; Out-Say ('  ' + (T 'pick_quit')) White
        $ans = (Read-Line (T 'pick_prompt')).ToLowerInvariant()
        if ($script:InputEnded -or $ans -in '0', 'q', 'x') { break }
        if ($ans -in 't', 'a') { $targets = @($found | ForEach-Object { $_.Path }); break }
        $n = 0
        if ([int]::TryParse($ans, [ref]$n) -and $n -ge 1 -and $n -le $found.Count) { $targets = @($found[$n - 1].Path) } else { Out-Say (T 'pick_bad') Yellow }
      }
    }
  }
  if (-not $targets) { Out-Say (T 'cancelled') Yellow; return 2 }
  if ($targets.Count -gt 1 -and -not (Read-YesNo (T 'uconfirm_many' @($targets.Count)) $true)) { Out-Say (T 'cancelled') Yellow; return 2 }
  $code = 0; $any = $false; $wasRestored = $false
  foreach ($d in $targets) {
    $items = @(Get-UninstallItems $d)
    $hasIni = Test-Path -LiteralPath (Join-Path $d 'DuskDial.ini')
    if ($items.Count -eq 0 -and -not $hasIni) { Out-Say (T 'u_nothing' @($d)) Yellow; continue }
    Write-Host ''; Out-Say (T 'u_list' @($d)) White
    foreach ($i in $items) { Out-Say ('  - ' + (Split-Path -Leaf $i)) Gray }
    $alsoIni = $false
    if ($hasIni) { $alsoIni = if ($Yes) { $RemoveIni.IsPresent } else { Read-YesNo (T 'u_ask_ini') $false } }
    $restore = $false
    if (Get-NewestBackup $d) { $restore = if ($Yes) { $RestoreBackup.IsPresent } else { Read-YesNo (T 'u_ask_restore') $false } }
    if ($alsoIni) { Out-Say ('  - DuskDial.ini') Gray }
    if (-not (Read-YesNo (T 'u_ask') $true)) { Out-Say (T 'cancelled') Yellow; $code = 2; continue }
    $r = Uninstall-FromFolder $d $alsoIni $restore
    foreach ($x in $r.Removed) { Out-Say (T 'u_removed' @((Split-Path -Leaf $x))) Green }
    if ($r.Restored) { $wasRestored = $true; Out-Say (T 'u_restored' @((Split-Path -Leaf $r.Restored))) Green }
    if ($hasIni -and -not $alsoIni) { Out-Say (T 'u_kept_ini') Gray }
    if (-not $r.Ok) { Out-Say (T 'u_fail' @($r.Error)) Red; Out-Say (T 'u_fail_hint') Yellow; Out-Say (T 'nothing_broken') Yellow; $code = 1 } else { $any = $true }
  }
  if ($DryRun) { Out-Say (T 'done_dry') Green; return 0 }
  if ($any -and $code -eq 0) { Write-Host ''; Out-Say (T $(if ($wasRestored) { 'u_done_restored' } else { 'u_done' })) Green }
  $code
}
function Invoke-Main {
  $script:L = Get-LangCode
  try { [Console]::OutputEncoding = [Text.Encoding]::UTF8 } catch { }
  Write-Host ''
  Out-Say (T 'title') Cyan
  Out-Say ('=' * 40) DarkGray
  Out-Say $(if ($Action -eq 'Install') { T 't_install' } else { T 't_uninstall' }) White
  $code = 1
  try {
    $code = if ($Action -eq 'Install') { Invoke-Install } else { Invoke-Uninstall }
  } catch {
    Out-Say (T 'error_head') Red
    Out-Say (T 'nothing_broken') Yellow
    Out-Say (T 'detail' @($_.Exception.Message)) DarkGray
    $code = 1
  }
  Wait-Key
  $code
}

# Dot-sourcing (tests) loads the functions only.
if ($MyInvocation.InvocationName -eq '.') { return }
exit (Invoke-Main)
