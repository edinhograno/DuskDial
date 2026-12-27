# Source: official release of 0x000NULL/vicehook (MIT); SHA-256 = digest shown on that release page, checked 2026-12-27.
# Downloads the pinned ViceHook release and extracts its C++ SDK into deps\SDK. Verifies SHA-256 (fails on mismatch).
$ErrorActionPreference = 'Stop'
$Tag    = 'v0.36.0'
$Asset  = 'ViceHook-0.36.0-windows-x64.zip'
$Sha256 = '327f61c78a29b6a2cea4ffe23f5f874ee2fd238bcc43ca085907a323a97c41f0'
$Url    = "https://github.com/0x000NULL/vicehook/releases/download/$Tag/$Asset"
$Root   = Split-Path -Parent $PSScriptRoot
$Dl     = Join-Path $Root 'deps\_dl'
New-Item -ItemType Directory -Force $Dl | Out-Null
$Zip = Join-Path $Dl $Asset
if (-not (Test-Path $Zip)) { Invoke-WebRequest -Uri $Url -OutFile $Zip -UseBasicParsing }
$h = (Get-FileHash $Zip -Algorithm SHA256).Hash.ToLower()
if ($h -ne $Sha256) { Remove-Item $Zip -Force; throw "SHA-256 mismatch for ${Asset}: $h" }
$Ex = Join-Path $Dl 'x'
if (Test-Path $Ex) { Remove-Item $Ex -Recurse -Force }
Expand-Archive $Zip $Ex
$Sdk = Join-Path $Root 'deps\SDK'
if (Test-Path $Sdk) { Remove-Item $Sdk -Recurse -Force }
$tpl = Join-Path $Ex 'templates\cpp\SDK'
if (-not (Test-Path (Join-Path $tpl 'lib\ViceHook.lib')) -or -not (Test-Path (Join-Path $tpl 'inc\main.h'))) { throw 'unexpected SDK layout in release zip' }
Copy-Item $tpl $Sdk -Recurse
Write-Host "ViceHook SDK $Tag ready in $Sdk"
