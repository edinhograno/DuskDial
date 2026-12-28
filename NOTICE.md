# Third-party notices / Avisos de terceiros

DuskDial's own code: MIT (see LICENSE). Unofficial fan project, not affiliated with, endorsed by or sponsored by Rockstar Games or Take-Two Interactive. "Grand Theft Auto" and "GTA VI" are trademarks of their owners. This repository contains no files from the game.

## ViceHook SDK (headers + import library, used at build time)
MIT, Copyright (c) 2026 Ethan Aldrich. https://github.com/0x000NULL/vicehook (pinned v0.36.0, see scripts/fetch-sdk.ps1).
The SDK is NOT stored here; CI downloads it and verifies its SHA-256. Its `natives.h` is adapted from the GTA VI NativeDB (ScriptHook VI), licensed CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/); that licence covers only its contributors' rights and grants nothing over Rockstar/Take-Two material.
ViceHook.dll contains MinHook (BSD-2-Clause, Tsuyoshi Horio). DuskDial does not ship ViceHook.dll.

## VODKA Continued / Kerosene
DuskDial runs from the VODKA mods folder through ViceHook. It does not bundle or modify VODKA. The Kerosene SDK (ACDevkit) is MIT.

## Fonts
The in-game panel uses the Windows system font "Segoe UI" (not bundled).

## Nunito (installer UI font)
Nunito, Copyright 2014 The Nunito Project Authors (https://github.com/googlefonts/nunito), licensed under the SIL Open Font License, Version 1.1 (https://openfontlicense.org). The Bold and ExtraBold static instances in `installer/fonts/` were generated from the official Nunito variable font (no design changes) and are embedded in DuskDial-Setup.exe together with the OFL text; their SHA-256 are in `installer/fonts/SHA256SUMS.txt`. Fonts are not sold on their own.

## Installer hero artwork
The palm illustration layers in `installer/art/palm_*.png` are artwork by the project owner, released under the project licence (MIT). The four trimmed layers are embedded in DuskDial-Setup.exe; the full-size source is not shipped.
