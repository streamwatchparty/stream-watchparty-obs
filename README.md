# Stream Watchparty

Independent third-party plugin for OBS Studio by [Stream Watchparty](https://streamwatchparty.com) — broadcast smooth **720p** live video playable natively inside **Discord Activities**, right alongside your existing Twitch, YouTube, or Kick stream.

> **Disclaimer:** Stream Watchparty is an independent third-party plugin and is not affiliated with, endorsed by, or maintained by the OBS Project.

## Features

- **1-Click Account Linking:** Connect your Stream Watchparty account in seconds directly from the OBS dock — no manual server URLs or stream keys to copy/paste.
- **Auto-Sync with OBS:** Toggle **Auto-stream when OBS goes live** and just hit your normal OBS **Start Streaming** button.
- **Dedicated Lightweight 720p Encoder:** Uses GPU hardware encoding (NVENC, AMD AMF, Intel QSV, or Apple VideoToolbox, falling back to `x264`) rescaled independently to `1280x720` (`2,200–2,500 kbps`, `2s` keyframe interval) while leaving your main 1080p/1440p Twitch/YouTube stream untouched.
- **Room & Quality Controls Inside OBS:** Pick your target Watchparty room, switch between `720p · 30 fps` and `720p · 60 fps`, copy your share link, and see live viewer count without leaving OBS.

## Installation

Download the latest release for your OS from [Releases](https://github.com/streamwatchparty/stream-watchparty-obs/releases) or [GitHub Actions](https://github.com/streamwatchparty/stream-watchparty-obs/actions):

- **Windows (Recommended — 1-Click Installer):** Close OBS Studio, run `stream-watchparty-*-windows-x64-Installer.exe`, and reopen OBS. Automatically detects OBS Studio 33+ vs. 28–32, installs into `C:\ProgramData\obs-studio\plugins\stream-watchparty\`, and registers a standard Windows uninstaller. *(Portable manual option: extract `-windows-x64.zip` into `C:\ProgramData\obs-studio\plugins\` and restart OBS.)* Then open **Docks → Stream Watchparty**.
- **macOS (OBS 31+):** Run the `.pkg` installer and restart OBS.
- **Ubuntu 24.04 (OBS 31+):** Install the `.deb` package (`sudo dpkg -i stream-watchparty-*.deb`) and restart OBS.

## Usage

1. In OBS Studio, open **Docks → Stream Watchparty**.
2. Click **Connect Stream Watchparty** and click **Approve OBS Studio** in your browser.
3. If this is your first time broadcasting, complete one-time **Creator Verification** in Watchparty Studio (see below).
4. Choose your **Target Watchparty Room** (or keep **Auto-create**) and leave **Auto-stream when OBS goes live** checked.
5. Click **Start Streaming** in OBS as usual — your Discord Watchparty goes live automatically!

## Creator Access (Free — Anti-Abuse Verification)

To keep broadcast ingest free and abuse-free, going live requires a free Stream Watchparty account verified in **Watchparty Studio** using one of the following:

- **Instant approval:** Connect a **Twitch Affiliate or Partner** account, or verify a **YouTube channel (100+ subscribers)**.
- **Manual approval:** Streaming on Kick, SOOP, CHZZK, Nimo TV, or a smaller/new channel? Submit a quick creator access request directly inside Watchparty Studio.
- **Public vs. Private Rooms:** Broadcasting to a **Public** Watchparty room requires starting your linked **Twitch or YouTube** stream in OBS alongside the plugin (within 2 minutes). **Private** rooms can broadcast standalone for testing or friends-only watchparties without streaming to another platform.

## Code Signing Status

Windows Authenticode code signing is currently **pending** (planning to reapply for open-source signing via [SignPath Foundation](https://signpath.org) once the plugin gains community adoption). Until signing is active, Windows releases ship unsigned with `CHECKSUMS.txt` SHA-256 verification hashes.

> **Windows 11 Smart App Control users:** If your PC blocks unsigned DLLs at load time, you can still stream directly into Stream Watchparty Discord Activities using **Aitum Multistream** or **OBS Multi-RTMP** via Watchparty Studio at [streamwatchparty.com](https://streamwatchparty.com).

See [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) for covered artifacts, build provenance, and security controls.

## Reporting Bugs & Issues

Please report bugs, crashes, or feature requests on [GitHub Issues](https://github.com/streamwatchparty/stream-watchparty-obs/issues).

## License

This project is licensed under the **GNU General Public License v2.0 or later** (`GPL-2.0-or-later`). See [LICENSE](LICENSE).
