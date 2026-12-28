<p align="center"><picture>
<source media="(prefers-color-scheme: dark)" srcset="assets/logos/duskdial-lockup-dark.svg">
<source media="(prefers-color-scheme: light)" srcset="assets/logos/duskdial-lockup-light.svg">
<img src="assets/logos/duskdial-lockup-light.svg" alt="DuskDial" width="420">
</picture></p>

<p align="center">
<a href="https://github.com/edinhograno/DuskDial/releases/latest">Baixar</a> ·
<a href="CHANGELOG.md">Changelog</a> ·
<a href="docs/UPDATE-PROTOCOL.md">Protocolo de atualização</a> ·
<a href="https://github.com/edinhograno/DuskDial/blob/main/README.md">English</a>
</p>

> **Aviso:** projeto fã **não oficial** e sem fins lucrativos. Não é afiliado, endossado nem patrocinado pela Rockstar Games nem pela Take-Two Interactive. Nenhum arquivo do jogo está neste repositório.

## O que é
**DuskDial** é um velocímetro customizado para **GTA VI** (plugin `.asi` para o ViceHook, carregado pelo VODKA Continued): três estilos de mostrador (**Dusk**, circular, **Nightrun**, um conta-giros neon, e **Coastline**, um arco minimalista de pôr do sol), número grande, km/h ou mph, cores e posição configuráveis, painel de ajustes dentro do jogo e atualização pelo próprio jogo.

## Requisitos
- GTA VI **1.0.2.1**, **offline**, cópia legítima sua. Este projeto não inclui nem distribui nenhum arquivo da Rockstar.
- **VODKA Continued** instalado e funcionando.
- **ViceHook** 0.36.0 ou mais novo (já vem com o VODKA / pasta de mods).
- Windows 10/11 64 bits.

## Instalação
### Instalação fácil (recomendada)
1. Baixe **`DuskDial-Setup-vX.Y.Z.exe`** na página de [Releases](https://github.com/edinhograno/DuskDial/releases/latest).
2. Dê dois cliques nele e siga a tela. O instalador **procura sozinho** o seu jogo e a pasta certa dos mods (VODKA Continued, Suspect e outros que usem o ViceHook), faz uma cópia de segurança da versão anterior e **não troca os seus ajustes** (`DuskDial.ini`). Não precisa de administrador nem de internet.
3. Abra o jogo. Para ajustar: tecla **Page Up** (**Page Up** ou **Backspace** fecham).

Para remover: abra o mesmo instalador de novo e escolha **Desinstalar** (ou rode com `--uninstall`). Se o instalador tinha guardado uma versão anterior que não era do DuskDial, ela é **restaurada** ("Voltamos à versão anterior"); depois ele apaga o que o DuskDial criou, inclusive as cópias de segurança do DuskDial. Seus ajustes (`DuskDial.ini`) ficam guardados, a menos que você marque essa opção (linha de comando: `--remove-ini`; `--remove-backups` também apaga as cópias quando não há versão anterior para restaurar).

**O Windows pode mostrar um aviso.** Como o instalador ainda é novo e não tem assinatura paga da Microsoft, o SmartScreen pode mostrar "Windows protegeu seu PC". Isso não significa que há vírus: clique em **Mais informações** e depois em **Executar assim mesmo**. Se quiser conferir antes, compare o SHA-256 do arquivo com o `SHA256SUMS.txt` da mesma página (`Get-FileHash DuskDial-Setup-vX.Y.Z.exe`); esse arquivo é assinado, veja [docs/UPDATE-PROTOCOL.md](docs/UPDATE-PROTOCOL.md). O código do instalador está na pasta [`installer/`](installer/) e é compilado pelo GitHub Actions.

Portas reconhecidas (layout de pastas conferido em instalações reais): **VODKA Continued** e **Suspect (Victory Suspect)**. Qualquer outra pasta que tenha o `ViceHook.dll` ou plugins `.asi` é detectada automaticamente; se o instalador não achar o seu jogo, ele pede para você apontar a pasta do jogo (a pasta dos mods ele encontra sozinho).

### Instalação manual
1. Baixe `DuskDial-vX.Y.Z.zip` (o pacote do plugin) na mesma página.
2. (Opcional) confira o SHA-256 com `SHA256SUMS.txt`: `Get-FileHash DuskDial-vX.Y.Z.zip`.
3. Extraia e copie **`DuskDial.asi`** para a **pasta de mods** (a mesma onde está o `ViceHook.dll`). Se quiser, copie também `DuskDial.ini`.
4. Abra o jogo. O velocímetro aparece ao dirigir. Para ajustar: tecla **Page Up** (**Page Up** ou **Backspace** fecham).

Se já usa outro velocímetro, remova-o da pasta de mods para não aparecerem dois.
## Controles
| | Teclado | Controle |
|---|---|---|
| Abrir painel | `Page Up` (configurável) | `LB+RB+VIEW` (configurável) |
| Fechar painel | `Page Up` / `Backspace` | `B` |
| Navegar | `↑ ↓` linhas · `← →` valor | direcional / analógico esquerdo |
| Trocar de aba (painel aberto) | `Tab` / `Shift+Tab` | `LB / RB` |
| Confirmar | `Enter` | `A` |
| Voltar | `Backspace` | `B` |
| Passo rápido (x10) | `Shift` | `RT` (configurável) |
| Restaurar padrão da linha | `Delete` | — |
| Recarregar config | `F5` | `Start` |

## Atualizações dentro do jogo
Ao abrir o jogo, o DuskDial consulta se há uma versão nova no GitHub e avisa no jogo. Abra o painel (Page Up) → aba **Sistema**: **Verificar agora** e **Atualizar agora** (baixa, confere hash e assinatura, instala; reinicie o jogo). O botão **Recarregar config** relê o `DuskDial.ini` sem reiniciar.

## FAQ
- **O instalador diz que o jogo está aberto.** Feche o jogo e tente de novo: o Windows não deixa trocar o arquivo enquanto o jogo roda.
- **Instalei na pasta errada / o instalador não achou meu jogo.** Abra o instalador de novo e use **Escolher pasta manualmente**: pode apontar a pasta do jogo ou a pasta dos mods (a que tem o ViceHook.dll).
- **Aparecem dois velocímetros.** Há outro velocímetro na mesma pasta de mods; apague o outro arquivo .asi (o instalador nunca apaga mods de ninguém).
- **Não aparece nada.** Confirme que `DuskDial.asi` está na mesma pasta do `ViceHook.dll` e que o VODKA abre. Veja `ViceHook.log`.
- **Antivírus acusou.** É um `.asi` (DLL) sem ofuscação; falsos positivos acontecem. Confira o SHA-256 e, só em último caso, exclua a pasta de mods.
- **Posso usar online?** Não. Só para o jogo offline.
- **Minhas configurações somem ao atualizar?** Não: `DuskDial.ini` nunca é sobrescrito.

## Desinstalar
Apague `DuskDial.asi` (e `DuskDial.ini`, `DuskDial*.asi.bak`, `DuskDial.asi.old*`, pasta `DuskDial.update`) da pasta de mods. Se havia um plugin anterior no lugar, copie de volta o backup `.asi.bak` mais antigo com o nome original.

## Segurança e privacidade
A **única** conexão de rede é a checagem de atualização para `https://api.github.com/repos/edinhograno/DuskDial/releases/latest` (no máximo a cada 6 h; envia só `User-Agent: DuskDial/<versão>`, sem identificação sua, sem telemetria). Para desligar: no `DuskDial.ini`, seção `[Update]`, `check=0`. Detalhes em [docs/UPDATE-PROTOCOL.md](docs/UPDATE-PROTOCOL.md) e [SECURITY.md](SECURITY.md).

## Compilar
`powershell scripts\fetch-sdk.ps1`, depois `cmake -S . -B build -G "Visual Studio 17 2022" -A x64` e `cmake --build build --config Release`. O instalador: `powershell scripts\build-installer.ps1` (usa o `csc.exe` que vem no Windows).

## Licença
MIT, veja [LICENSE](LICENSE) e [NOTICE.md](NOTICE.md).
