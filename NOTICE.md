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
