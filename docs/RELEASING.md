# Releasing

## Versioning policy (SemVer)
`MAJOR.MINOR.PATCH`. PATCH = fixes. MINOR = new features, backward-compatible config. MAJOR = breaking config or behavior. Betas: `X.Y.Z-beta.N` (published as GitHub pre-release; only users with `channel=beta` get them). A tag is never reused or moved.

## One place for the version
`#define DD_VERSION "X.Y.Z"` in **`src/updater/dd_update_config.h`**. `scripts\sync-from-workdir.ps1` copies it to the root `VERSION` file (or edit `VERSION` by hand). The release workflow fails unless tag = `VERSION` = `DD_VERSION`, the CHANGELOG has a section for it, `DD_REPO_OWNER/NAME` = the repository, and `DD_PUBKEY_0` is not all zeros.

## Cutting a release
1. `main` is green (Actions, build).
2. Bump the version (above).
3. CHANGELOG.md: move `[Unreleased]` items under `## [X.Y.Z] - YYYY-MM-DD`; fix the compare links at the bottom.
4. `powershell scripts\privacy-scan.ps1` passes.
5. Commit `release: vX.Y.Z` and push `main`.
6. `git tag vX.Y.Z` then `git push origin vX.Y.Z` (the tagged commit must be on `main`).
7. Workflow `release`: job `build` (validate, build, package) then job `publish` (waits for your approval in environment `release`; checks zip hash and zip entries; signs `SHA256SUMS.txt`; verifies the signature with the key embedded in the plugin; attests provenance; creates the Release with `DuskDial-vX.Y.Z.zip` (plugin zip for the in-game updater), `DuskDial-Setup-vX.Y.Z.exe` (installer, built by `scripts/build-installer.ps1` with the csc that ships with Windows; checked to embed the same `DuskDial.asi` as the zip), `SHA256SUMS.txt`, `SHA256SUMS.txt.sig`). Unsigned releases are refused.
8. Antivirus hygiene: upload `DuskDial.asi` manually to Microsoft Defender WDSI (https://www.microsoft.com/wdsi/filesubmission) and VirusTotal; note the SHA-256 (already in the release notes).
9. Smoke test: install the previous version, start the game, confirm the update notice and the update itself.

Verify a download: `gh attestation verify DuskDial-vX.Y.Z.zip -R edinhograno/DuskDial` and `Get-FileHash` against `SHA256SUMS.txt`.

## Signing key (do once, offline)
```
openssl genpkey -algorithm ed25519 -out dd-signing.pem
openssl pkey -in dd-signing.pem -pubout -outform DER | tail -c 32 | xxd -p -c 64
```
Put the 64 hex chars in `DD_PUBKEY_0` (rotation: next key in `DD_PUBKEY_1`). Store `dd-signing.pem` somewhere safe outside the repo; paste its content as secret `DUSKDIAL_SIGNING_KEY` of environment `release` (not a repository secret). `*.pem` is git-ignored.

## Owner TODO (GitHub settings, cannot be done by CI)
- [ ] Account: 2FA on.
- [ ] Settings, Branches: protect `main` (pull request required or at least no force-push / no deletion; code owners review for `.github/` and `src/updater/`).
- [ ] Settings, Rules, Tags: ruleset for `v*` (restrict creation to you, block update and delete).
- [ ] Settings, Environments, `release`: required reviewer = you; deployment branches and tags = `v*` tags only; secret `DUSKDIAL_SIGNING_KEY`.
- [ ] Settings, General: enable **Immutable releases**.
- [ ] Settings, Code security: secret scanning and push protection on; Dependabot alerts on.
- [ ] Settings, Actions: allow only actions you use; default workflow token = read-only.
- [ ] Generate the signing key offline (above) and fill `DD_PUBKEY_0`.

## Yanking a bad release
Mark as pre-release or delete it in the GitHub UI so `releases/latest` falls back to the previous stable; publish a fixed PATCH. For an emergency, a newer signed `SHA256SUMS.txt` may carry `# blocked_versions=` / `# min_safe_version=` / `# disable_autoupdate=1` header lines (see UPDATE-PROTOCOL).

## Reproducibility note
Builds use windows-2022, `/Brepro`, a sorted zip with fixed timestamps; toolchain versions are printed in the release notes. The trust anchor is the ed25519 signature, not bit-for-bit rebuilds. `DuskDial-Setup.exe` is not reproducible: the .NET Framework compiler stamps a build time and a unique module ID, so two builds of the same source have different hashes. Verify the release by its signed `SHA256SUMS.txt` and the build attestation.

## SDK provenance
`scripts\fetch-sdk.ps1` pins ViceHook v0.36.0 (publisher 0x000NULL, asset digest shown on the release page, 2026-12-27). `ViceHook.lib` is a prebuilt binary and a trusted root: bump the pin only after reading the release notes.
