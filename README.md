# Stream Watchparty for OBS Studio

Official OBS Studio plugin for [Stream Watchparty](https://streamwatchparty.com) — broadcast smooth **720p** live video playable natively inside **Discord Activities**, right alongside your existing Twitch, YouTube, or Kick stream.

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
3. Choose your **Target Watchparty Room** (or keep **Auto-create**) and leave **Auto-stream when OBS goes live** checked.
4. Click **Start Streaming** in OBS as usual — your Discord Watchparty goes live automatically!

## Code Signing Policy

Free code signing provided by [SignPath.io](https://signpath.io), certificate by [SignPath Foundation](https://signpath.org).

See [CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md) for signing status, covered Windows artifacts, and build provenance details.

## License

This project is licensed under the **GNU General Public License v2.0 or later** (`GPL-2.0-or-later`). See [LICENSE](LICENSE).
