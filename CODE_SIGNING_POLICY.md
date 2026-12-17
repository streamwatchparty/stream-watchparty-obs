# Code Signing Policy

> **Status:** Windows code signing is currently pending open-source approval (planned via [SignPath Foundation](https://signpath.org)). Releases currently ship unsigned with `CHECKSUMS.txt` SHA-256 verification hashes.

## Overview & Status

This policy governs how Windows binaries for **Stream Watchparty** (`streamwatchparty/stream-watchparty-obs`), an independent third-party plugin for OBS Studio, are built and signed.

- **Current Status:** Pending **SignPath Foundation** open-source approval. Until signing credentials are active, Windows releases remain unsigned and are accompanied by `CHECKSUMS.txt` SHA-256 verification hashes. Once approved, Windows binaries will be signed automatically during GitHub Releases.
- **Verified Publisher:** Signed Windows binaries will display **SignPath Foundation** as the verified publisher.

## Covered Artifacts

When active, code signing applies only to first-party Windows binaries compiled from this repository:

- `stream-watchparty.dll` (OBS Studio plugin module)
- `stream-watchparty-<version>-windows-x64-Installer.exe` (1-click Windows installer)

Portable source archives, macOS packages, Linux `.deb` packages, and debug symbol archives are covered by published SHA-256 checksums (`CHECKSUMS.txt`) or platform-native tooling.

## Build Provenance & Security Controls

- All release builds execute strictly inside GitHub Actions on GitHub-hosted runners directly from this public repository.
- Locally built developer binaries are never submitted for release signing.
- Every release signing request requires explicit approver authorization with multi-factor authentication (MFA).

## Team Roles

- **Project Owner, Maintainer & Signing Approver:** `@streamwatchparty`

## Verification

Once signed releases are published, anyone on Windows can verify Authenticode signatures:

1. Right-click the `.exe` installer or `stream-watchparty.dll` and select **Properties**.
2. Open the **Digital Signatures** tab.
3. Confirm the signer is listed as **SignPath Foundation** and the status shows the digital signature is OK.

## Privacy & Security

- **Privacy Policy:** https://streamwatchparty.com/privacy
- **Security Reporting:** See [SECURITY.md](SECURITY.md) or email `support@streamwatchparty.com`.
