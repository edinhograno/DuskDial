# Update protocol (v1)

Agreed between the Release and Updater roles. Repo: `edinhograno/DuskDial`. Constants live in `src/updater/dd_update_config.h` (`DD_VERSION`, `DD_REPO_OWNER`, `DD_REPO_NAME`, `DD_PUBKEY_0/1`). The updater refuses to install while keys are all zero or owner/repo contain `<`.

## Endpoints
- Stable: `GET https://api.github.com/repos/edinhograno/DuskDial/releases/latest` (never drafts or pre-releases).
- Beta (`channel=beta`): `GET .../releases?per_page=10`, first non-draft entry.
- Headers: `User-Agent: DuskDial/<version>`, `Accept: application/vnd.github+json`, `X-GitHub-Api-Version: 2022-11-28`, `If-None-Match: <etag>`. No token, no cookies, nothing else.
- Fields read: `tag_name`, `prerelease`, `draft`, `assets[].name/size/browser_download_url`, `body`.

## Version rules
- Accepted tags: `^v\d+\.\d+\.\d+(-beta\.\d+)?$`; others are ignored.
- SemVer compare, numeric; `X.Y.Z-beta.N` < `X.Y.Z`; betas compare by N.
- Offer only if remote > local. Never downgrade automatically.
- The stable channel never offers pre-releases; the beta channel offers both.

## Etiquette
- Auto check at most once per 6 h (`lastcheck` kept in `DuskDial.ini` `[Update]`; the ETag is kept in memory only). `304` = nothing new.
- Manual "Check now": at most once per 60 s.
- HTTP 403/429 or `X-RateLimit-Remaining: 0`: back off 24 h (or to `Retry-After` / `X-RateLimit-Reset` if later).
- Network failure: silent, retry at the next window. Never block the game thread.
- Disable everything: `[Update] check=0`. Installing is always a user click.

## Assets (exact names, picked by constructed name)
| Asset | Content |
|---|---|
| `DuskDial-vX.Y.Z.zip` | flat entries only: `DuskDial.asi`, `DuskDial.ini`, `README.md`, `LICENSE`, `NOTICE.md`; no folders, no `..`, no absolute paths; `.asi` <= 5 MB |
| `DuskDial-Setup-vX.Y.Z.exe` | player-facing installer (embeds the same `DuskDial.asi`). NOT used by the in-game updater, which requests only `DuskDial-vX.Y.Z.zip` by its constructed name; the exe is listed in the signed manifest so players can verify it |
| `SHA256SUMS.txt` | one line per asset: `<hex64>  DuskDial-vX.Y.Z.zip` and `<hex64>  DuskDial-Setup-vX.Y.Z.exe`, optionally preceded by signed header lines (below). The updater looks up only the zip line and ignores the others |
| `SHA256SUMS.txt.sig` (MANDATORY) | raw 64-byte ed25519 over the exact bytes of `SHA256SUMS.txt`; public key embedded as `DD_PUBKEY_0`/`_1` |

Optional header lines in `SHA256SUMS.txt` (covered by the signature): `# expires=<unix>`, `# min_safe_version=X.Y.Z`, `# blocked_versions=a,b`, `# disable_autoupdate=1`.

## Client rules
HTTPS only; hosts `api.github.com`, `github.com`, `objects.githubusercontent.com`; verify the signature on `SHA256SUMS.txt` and the zip's SHA-256 on the same in-memory bytes before extracting; `DuskDial.ini` is never overwritten; release `body` is plain text, truncated, control characters stripped. Any failure leaves the installed version untouched.

## Install procedure
Back up `DuskDial.asi` to `DuskDial.asi.bak`, stage in `DuskDial.update\`, move the new file in with an atomic replace (rename-while-loaded is allowed on NTFS); the new build is active at the **next game start**. No hot reload of downloaded code. Revert restores the `.bak`. All writes to `DuskDial.ini` are atomic (temp file + replace).
