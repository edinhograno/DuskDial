<p align="center"><picture>
<source media="(prefers-color-scheme: dark)" srcset="assets/logos/duskdial-lockup-dark.svg">
<source media="(prefers-color-scheme: light)" srcset="assets/logos/duskdial-lockup-light.svg">
<img src="assets/logos/duskdial-lockup-light.svg" alt="DuskDial" width="420">
</picture></p>

<p align="center">
<a href="https://github.com/edinhograno/DuskDial/releases/latest">Download</a> ·
<a href="CHANGELOG.md">Changelog</a> ·
<a href="docs/UPDATE-PROTOCOL.md">Update protocol</a>
</p>

> **Aviso / Notice:** projeto fã **não oficial** e sem fins lucrativos. Não é afiliado, endossado nem patrocinado pela Rockstar Games nem pela Take-Two Interactive. *Unofficial, free fan project; not affiliated with, endorsed by or sponsored by Rockstar Games or Take-Two Interactive.* Nenhum arquivo do jogo está neste repositório / No game files are in this repository.

# 🇧🇷 Português

## O que é
**DuskDial** é um velocímetro customizado para **GTA VI** (plugin `.asi` para o ViceHook, carregado pelo VODKA Continued): mostrador circular com ponteiro, número grande, km/h ou mph, cores e posição configuráveis, painel de ajustes dentro do jogo e atualização pelo próprio jogo.

*(screenshots: em breve — `docs/img/screenshot-dial.png`, `docs/img/screenshot-panel.png`)*

## Requisitos
- GTA VI **1.0.2.1**, **offline**, cópia legítima sua. Este projeto não inclui nem distribui nenhum arquivo da Rockstar.
- **VODKA Continued** instalado e funcionando.
- **ViceHook** 0.36.0 ou mais novo (já vem com o VODKA / pasta de mods).
- Windows 10/11 64 bits.

## Instalação
1. Baixe `DuskDial-vX.Y.Z.zip` na página de [Releases](https://github.com/edinhograno/DuskDial/releases/latest).
2. (Opcional) confira o SHA-256 com `SHA256SUMS.txt`: `Get-FileHash DuskDial-vX.Y.Z.zip`.
3. Extraia e copie **`DuskDial.asi`** para a **pasta de mods do VODKA** (a mesma onde está o `ViceHook.dll`). Se quiser, copie também `DuskDial.ini`.
4. Abra o jogo. O velocímetro aparece ao dirigir. Para ajustar: tecla **F12**.

Se já usa outro velocímetro, remova-o da pasta de mods para não aparecerem dois.

## Controles
| | Teclado | Controle |
|---|---|---|
| Abrir/fechar painel | `F12` (configurável) | `LB+RB+VIEW` (configurável) |
| Navegar | `↑ ↓` linhas · `← →` valor | direcional / analógico esquerdo |
| Trocar de aba | `PageUp/PageDown` ou `Tab` | `LB / RB` |
| Confirmar | `Enter` | `A` |
| Voltar / sair | `Backspace` / `Esc` | `B` |
| Passo rápido (x10) | `Shift` | `RT` (configurável) |
| Restaurar padrão da linha | `Delete` | — |
| Recarregar config | `F5` | `Start` |

## Atualizações dentro do jogo
Ao abrir o jogo, o DuskDial consulta se há uma versão nova no GitHub e avisa no jogo. Abra o painel (F12) → aba **Atualizações**: **Verificar agora**, **Atualizar agora** (baixa, confere hash/assinatura, instala; reinicie o jogo) e **Reverter**. O botão **Recarregar config** relê o `DuskDial.ini` sem reiniciar.

## FAQ
- **Não aparece nada.** Confirme que `DuskDial.asi` está na mesma pasta do `ViceHook.dll` e que o VODKA abre. Veja `ViceHook.log`.
- **Antivírus acusou.** É um `.asi` (DLL) sem ofuscação; falsos positivos acontecem. Confira o SHA-256 e, só em último caso, exclua a pasta de mods.
- **Posso usar online?** Não. Só para o jogo offline.
- **Minhas configurações somem ao atualizar?** Não: `DuskDial.ini` nunca é sobrescrito.

## Desinstalar
Apague `DuskDial.asi` (e `DuskDial.ini`, `DuskDial.asi.bak`, pasta `DuskDial.update`) da pasta de mods.

## Segurança e privacidade
A **única** conexão de rede é a checagem de atualização para `https://api.github.com/repos/edinhograno/DuskDial/releases/latest` (no máximo a cada 6 h; envia só `User-Agent: DuskDial/<versão>`, sem identificação sua, sem telemetria). Para desligar: no `DuskDial.ini`, seção `[Update]`, `check=0`. Detalhes em [docs/UPDATE-PROTOCOL.md](docs/UPDATE-PROTOCOL.md) e [SECURITY.md](SECURITY.md).

## Compilar
`powershell scripts\fetch-sdk.ps1`, depois `cmake -S . -B build -G "Visual Studio 17 2022" -A x64` e `cmake --build build --config Release`.

## Licença
MIT, veja [LICENSE](LICENSE) e [NOTICE.md](NOTICE.md).

---

# 🇬🇧 English

## What it is
**DuskDial** is a custom speedometer for **GTA VI** (an `.asi` plugin for ViceHook, loaded by VODKA Continued): round dial with needle, big number, km/h or mph, configurable colors and position, an in-game settings panel and in-game updates.

## Requirements
- GTA VI **1.0.2.1**, **offline**, your own legitimate copy. This project ships no Rockstar files.
- **VODKA Continued** installed and working.
- **ViceHook** 0.36.0 or newer (bundled with VODKA / the mods folder).
- Windows 10/11 x64.

## Install
1. Download `DuskDial-vX.Y.Z.zip` from [Releases](https://github.com/edinhograno/DuskDial/releases/latest).
2. (Optional) verify with `SHA256SUMS.txt`: `Get-FileHash DuskDial-vX.Y.Z.zip`.
3. Extract and copy **`DuskDial.asi`** into the **VODKA mods folder** (next to `ViceHook.dll`). Optionally copy `DuskDial.ini` too.
4. Start the game. The speedometer shows while driving; **F12** opens settings.

## Controls
| | Keyboard | Gamepad |
|---|---|---|
| Open/close panel | `F12` (configurable) | `LB+RB+VIEW` (configurable) |
| Navigate | `↑ ↓` rows · `← →` value | d-pad / left stick |
| Switch tab | `PageUp/PageDown` or `Tab` | `LB / RB` |
| Confirm | `Enter` | `A` |
| Back / close | `Backspace` / `Esc` | `B` |
| Fast step (x10) | `Shift` | `RT` (configurable) |
| Reset row to default | `Delete` | — |
| Reload config | `F5` | `Start` |

## In-game updater
On start DuskDial checks GitHub for a newer release and shows a notice. Open the panel → **Updates** tab: **Check now**, **Update now** (downloads, verifies hash/signature, installs; restart the game) and **Revert**. **Reload config** re-reads `DuskDial.ini` without restarting.

## FAQ
- **Nothing shows up.** `DuskDial.asi` must sit beside `ViceHook.dll`; check `ViceHook.log`.
- **Antivirus warning.** Plain, non-obfuscated `.asi` DLL; false positives happen. Verify the SHA-256; exclude only the mods folder as a last resort.
- **Online play?** No. Offline single-player only.
- **Do updates reset my settings?** No, `DuskDial.ini` is never overwritten.

## Uninstall
Delete `DuskDial.asi` (plus `DuskDial.ini`, `DuskDial.asi.bak`, `DuskDial.update\`) from the mods folder.

## Security & privacy
The **only** network call is the update check to `https://api.github.com/repos/edinhograno/DuskDial/releases/latest` (at most every 6 h; sends only `User-Agent: DuskDial/<version>`; no identifiers, no telemetry). Disable it with `check=0` under `[Update]` in `DuskDial.ini`. See [docs/UPDATE-PROTOCOL.md](docs/UPDATE-PROTOCOL.md) and [SECURITY.md](SECURITY.md).

## Build
`powershell scripts\fetch-sdk.ps1`, then `cmake -S . -B build -G "Visual Studio 17 2022" -A x64` and `cmake --build build --config Release`.

## License
MIT, see [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md).
