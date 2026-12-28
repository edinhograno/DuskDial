# Changelog

All notable changes to this project are documented here. Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versioning: [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.1.0] - 2026-12-28
### Added
- First public release: round dial speedometer (km/h or mph), in-game settings panel (keyboard and gamepad), DuskDial branding.
- Easy installer `DuskDial-Setup-vX.Y.Z.exe` (double-click, PT/EN, no admin): finds the game and its mods folder by itself (running processes, Windows registry and shortcuts, launcher data, bounded drive scan), backs up the previous version, keeps `DuskDial.ini`, verifies the file hash before replacing it, rolls back on failure, and uninstalls. Published next to the plugin zip; the in-game updater still uses only `DuskDial-vX.Y.Z.zip`.
- In-game update check via GitHub Releases; every update is verified against a signed SHA-256 manifest (ed25519) before install.

### Changed
- The speedometer is shown only to the driver and is hidden during cutscenes (it no longer appears for passengers).
- Update card in the settings panel: status text is lilac and the success state uses a drawn check mark.
- Panel header: logo and wordmark are optically centred.

[Unreleased]: https://github.com/edinhograno/DuskDial/compare/v0.1.0...HEAD
[0.1.0]: https://github.com/edinhograno/DuskDial/releases/tag/v0.1.0
