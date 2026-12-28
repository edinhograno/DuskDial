// DuskDial updater: the ONLY file the release script / user edits (scripts\set-repo.ps1 fills the quoted values).
#pragma once
#define DD_VERSION        "0.2.1"          // local version, SemVer X.Y.Z
#define DD_REPO_OWNER     "edinhograno"
#define DD_REPO_NAME      "DuskDial"
#define DD_ASSET_PREFIX   "DuskDial-v"     // zip = DD_ASSET_PREFIX + X.Y.Z + ".zip"
#define DD_PLUGIN_FILE    "DuskDial.asi"
#define DD_INI_FILE       "DuskDial.ini"
// ed25519 public keys, 64 hex chars each (current + next, for rotation). All zero = not configured: the updater
// still CHECKS for news but refuses to INSTALL.
#define DD_PUBKEY_0 "ec09b9a4c745fbe544073b3c211487f76313a36b0b1241fbf740c490c82884f3"
#define DD_PUBKEY_1 "0000000000000000000000000000000000000000000000000000000000000000"
