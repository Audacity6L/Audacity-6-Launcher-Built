<img width="1037" height="696" alt="Audacity6 Launcher" src="https://github.com/user-attachments/assets/955c4c76-5ed9-4380-af40-639affd1d234" />

# Audacity6 Launcher

A lightweight, native **C++20 / Direct2D / WinHTTP** multi-port Windows launcher (~800 KB single executable, zero Electron bloat, zero embedded secrets, 100% open source) supporting **Audacity6**, **LarpCity**, **Larp-AMD**, **VODKA**, **CNF**, **ReVIctory**, **FoxHound**, **Darner**, and **custom ports** — with built-in Save Manager, Session Telemetry, Shader Cache controls, and Multiplayer.

---

## Features

- **Multi-Port & Compatibility Host Selector:** Switch seamlessly between **Audacity6**, **LarpCity**, **Larp-AMD**, **VODKA**, **CNF (Original)**, **ReVIctory**, **FoxHound**, **Darner**, or any **Custom Port** (`.exe` / `.cmd` / `.bat`) from the **Ports** tab. Includes one-click **Auto-Detect**, automatic `series-s.cmd` / `series-x.cmd` selection, `game-dir.txt` bootstrap, and direct repository links.
- **Save-File Manager & Inspector:** Browse local saves, inspect file headers (hex & ASCII preview), back up all saves to a timestamped ZIP, or import/export save files safely with automatic pre-import backups.
- **Post-Session Telemetry Overview:** Automatically parses local run logs after you close the game to compare FPS, 1% lows, hitches, GPU utilization, RAM/VRAM footprint, and crash codes against your previous session.
- **Profiles & Hardware Settings:** Switch between Singleplayer, Multiplayer RP, and Low-VRAM Safe profiles; configure resolution (`1600x900` / `1920x1080` / `2560x1440` / `3440x1440`), FPS cap, console target (`Profile S` / `Profile X`), FSR 3 FrameGen, F3 Performance HUD, 1-minute gameplay screenshots, Shader Pre-Warming, and Logo Position.
- **Automatic Update Node Sync & Custom Forks:** Connects to the official Audacity6 Update Node on startup, displays release notes, and downloads/installs updates via **BitTorrent (`aria2c`)** or built-in **HTTPS ZIP** fallback. Point to any custom `manifest.json` in the **Install** tab (non-official nodes display a top security warning banner).
- **Discord OAuth2 Verification Gate:** Links your Verified Discord account via browser OAuth2 for Online Multiplayer without storing any bot tokens or client secrets in the launcher binary.
- **AmericasM Servers:** Browse and search the public servers of [AmericasM](https://americasm.tech), a separate multiplayer program, and join one with the AmericasM installed on your PC. The launcher does not bundle or download AmericasM.
- **Multi-Language Support (10 Built-In + Community Locales):** Built-in support for **English, Finnish (`fi`), Arabic (`ar`), German (`de`), Spanish (`es`), French (`fr`), Turkish (`tr`), Polish (`pl`), Russian (`ru`), and Portuguese (`pt`)**. Add any language by placing `locales/<code>.json` next to `AudacityLauncher.exe`.

---

## Quick Start

1. Download **`AudacityLauncher.exe`** (or the release `.zip`) from the [**Releases**](../../releases/latest) page.
2. Place `AudacityLauncher.exe` into your game directory and launch it.
3. Open the **Ports** tab to pick **Audacity6** or auto-detect/configure **LarpCity**, **Larp-AMD**, **VODKA**, **CNF**, **ReVIctory**, **FoxHound**, **Darner**, or a **Custom Port**.
4. *(Optional for Audacity6 updates)* Open the **Install** tab and click **Install / Sync** to pull the latest build from the Update Node.
5. Click **LAUNCH**.

> **Optional BitTorrent Auto-Sync:** Place `aria2c.exe` next to `AudacityLauncher.exe` to download bundles directly via BitTorrent inside the launcher. Without `aria2c.exe`, the launcher automatically uses the built-in HTTPS ZIP downloader when available.

---

## Custom Update Nodes (`manifest.json`)

To host your own community Update Node, serve a JSON file matching `manifest_example.json`:

```json
{
  "version": "1.0.3",
  "notes": "Release notes shown in the launcher",
  "magnet": "magnet:?xt=urn:btih:...",
  "torrent_url": "https://example.com/bundle.torrent",
  "zip_url": "https://example.com/bundle.zip",
  "default_server": "127.0.0.1:30120"
}
```

Enter your URL under **Install → Update Node / Manifest URL**.

---

## Screenshots

<img width="1037" height="687" alt="Screenshot 1" src="https://github.com/user-attachments/assets/ce5fae20-ade1-45a8-a0c2-a7f3b7315352" />
<img width="1037" height="687" alt="Screenshot 2" src="https://github.com/user-attachments/assets/82f99cb8-844f-4195-8326-6e77f7a43198" />
<img width="1037" height="687" alt="Screenshot 3" src="https://github.com/user-attachments/assets/a0179aaa-c4dc-4beb-ac5c-65d4912178b4" />
<img width="1037" height="687" alt="Screenshot 4" src="https://github.com/user-attachments/assets/679b79b0-b973-41d1-aa5e-5f4e001648f2" />

## Other Links

- [Official Discord](https://discord.gg/USJFxrpCM4) — https://discord.gg/USJFxrpCM4

---

## Building from Source (Windows x64)

### Requirements
- **Visual Studio 2022** (or Build Tools for Visual Studio) with **Desktop development with C++** (MSVC x64 + Windows 10/11 SDK)

### Build
```bat
build.bat
```
This compiles `src/main.cpp` + `src/app.rc` with `/O2 /std:c++20 /MT` (statically linked CRT, zero external DLL dependencies) and outputs `AudacityLauncher.exe`.

---

## Privacy & Security

- Contains **zero** embedded secrets, tokens, or telemetry.
- No local machine paths are compiled into release binaries.
- Built with standard Windows APIs only (`Direct2D`, `DirectWrite`, `WIC`, `WinHTTP`, `DWM`).

---

## License

MIT License — see [LICENSE](LICENSE).
