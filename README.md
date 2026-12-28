<p align="center"><picture>
<source media="(prefers-color-scheme: dark)" srcset="assets/logos/duskdial-lockup-dark.svg">
<source media="(prefers-color-scheme: light)" srcset="assets/logos/duskdial-lockup-light.svg">
<img src="assets/logos/duskdial-lockup-light.svg" alt="DuskDial" width="420">
</picture></p>

<p align="center">
<a href="https://github.com/edinhograno/DuskDial/releases/latest">Download</a> ·
<a href="CHANGELOG.md">Changelog</a> ·
<a href="docs/UPDATE-PROTOCOL.md">Update protocol</a> ·
<a href="https://github.com/edinhograno/DuskDial/blob/main/README.pt-BR.md">Português (Brasil)</a>
</p>

> **Notice:** unofficial, free fan project; not affiliated with, endorsed by or sponsored by Rockstar Games or Take-Two Interactive. No game files are in this repository.

## What it is
**DuskDial** is a custom speedometer for **GTA VI** (an `.asi` plugin for ViceHook, loaded by VODKA Continued): three dial styles (**Dusk**, a round dial, **Nightrun**, a neon tachometer, and **Coastline**, a minimal sunset arc), big number, km/h or mph, configurable colors and position, an in-game settings panel and in-game updates.

## Requirements
- GTA VI **1.0.2.1**, **offline**, your own legitimate copy. This project ships no Rockstar files.
- **VODKA Continued** installed and working.
- **ViceHook** 0.36.0 or newer (bundled with VODKA / the mods folder).
- Windows 10/11 x64.

## Install
### Easy install (recommended)
1. Download **`DuskDial-Setup-vX.Y.Z.exe`** from [Releases](https://github.com/edinhograno/DuskDial/releases/latest).
2. Double-click it and follow the screen. The installer **finds your game and the right mods folder by itself** (VODKA Continued, Suspect and other ports that use ViceHook), backs up the previous version and **never overwrites your settings** (`DuskDial.ini`). No administrator rights, no internet needed.
3. Start the game. **Page Up** opens settings (**Page Up** or **Backspace** closes).

To remove it: open the same installer again and choose **Uninstall** (or run it with `--uninstall`). If the installer had saved a previous version that was not DuskDial, it is **restored** ("Went back to the previous version"); then everything DuskDial created, including DuskDial's own backups, is deleted. Your settings (`DuskDial.ini`) stay unless you tick that option (command line: `--remove-ini`; `--remove-backups` also deletes backups when there is no previous version to restore).

**Windows may show a warning.** The installer is new and has no paid Microsoft code-signing certificate, so SmartScreen may say "Windows protected your PC". That does not mean it is malware: click **More info**, then **Run anyway**. To check first, compare the file's SHA-256 with `SHA256SUMS.txt` from the same release page (`Get-FileHash DuskDial-Setup-vX.Y.Z.exe`); that file is signed, see [docs/UPDATE-PROTOCOL.md](docs/UPDATE-PROTOCOL.md). The installer source is in [`installer/`](installer/) and is built by GitHub Actions.

Recognized ports (folder layout checked on real installs): **VODKA Continued** and **Suspect (Victory Suspect)**. Any other folder that holds `ViceHook.dll` or `.asi` plugins is detected automatically; if the installer cannot find your game it asks you to pick the game folder (it finds the mods folder inside by itself).

### Manual install
1. Download `DuskDial-vX.Y.Z.zip` (the plugin package) from the same page.
2. (Optional) verify with `SHA256SUMS.txt`: `Get-FileHash DuskDial-vX.Y.Z.zip`.
3. Extract and copy **`DuskDial.asi`** into the **mods folder** (next to `ViceHook.dll`). Optionally copy `DuskDial.ini` too.
4. Start the game. The speedometer shows while driving; **Page Up** opens settings (**Page Up** or **Backspace** closes).
## Controls
| | Keyboard | Gamepad |
|---|---|---|
| Open panel | `Page Up` (configurable) | `LB+RB+VIEW` (configurable) |
| Close panel | `Page Up` / `Backspace` | `B` |
| Navigate | `↑ ↓` rows · `← →` value | d-pad / left stick |
| Switch tab (panel open) | `Tab` / `Shift+Tab` | `LB / RB` |
| Confirm | `Enter` | `A` |
| Back | `Backspace` | `B` |
| Fast step (x10) | `Shift` | `RT` (configurable) |
| Reset row to default | `Delete` | — |
| Reload config | `F5` | `Start` |

## In-game updater
On start DuskDial checks GitHub for a newer release and shows a notice. Open the panel (Page Up) → **System** tab: **Check now** and **Update now** (downloads, verifies hash and signature, installs; restart the game). **Reload config** re-reads `DuskDial.ini` without restarting.

## FAQ
- **Nothing shows up.** `DuskDial.asi` must sit beside `ViceHook.dll`; check `ViceHook.log`.
- **Antivirus warning.** Plain, non-obfuscated `.asi` DLL; false positives happen. Verify the SHA-256; exclude only the mods folder as a last resort.
- **Online play?** No. Offline single-player only.
- **Do updates reset my settings?** No, `DuskDial.ini` is never overwritten.

## Uninstall
Delete `DuskDial.asi` (plus `DuskDial.ini`, `DuskDial*.asi.bak`, `DuskDial.update\`) from the mods folder. If a previous plugin was in its place, copy the oldest `.asi.bak` back under the original name.

## Security & privacy
The **only** network call is the update check to `https://api.github.com/repos/edinhograno/DuskDial/releases/latest` (at most every 6 h; sends only `User-Agent: DuskDial/<version>`; no identifiers, no telemetry). Disable it with `check=0` under `[Update]` in `DuskDial.ini`. See [docs/UPDATE-PROTOCOL.md](docs/UPDATE-PROTOCOL.md) and [SECURITY.md](SECURITY.md).

## Build
`powershell scripts\fetch-sdk.ps1`, then `cmake -S . -B build -G "Visual Studio 17 2022" -A x64` and `cmake --build build --config Release`. The installer: `powershell scripts\build-installer.ps1` (uses the `csc.exe` that ships with Windows).

## License
MIT, see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).
