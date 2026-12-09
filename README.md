# Audacity6 Launcher

A lightweight, native **C++20 / Direct2D / WinHTTP** Windows launcher for **Audacity6** (~535 KB single executable — zero Electron bloat, zero embedded secrets, 100% open source).

---

## Features

- **Automatic Update Node Sync:** Connects to the official Audacity6 Update Node on startup, displays release notes, and downloads/installs updates automatically via **BitTorrent (`aria2c`)** or built-in **HTTPS ZIP** fallback.
- **Fork & Custom Update Node Support:** Anyone can fork this launcher or point it to a custom `manifest.json` Update Node in the **Install** tab (so the community can always keep developing even if the official node goes offline). Non-official nodes display a top security warning banner.
- **Discord OAuth2 Verification Gate:** Links your Verified Discord account via browser OAuth2 without storing any bot tokens or client secrets in the launcher binary.
- **Profiles & Hardware Settings:** Switch between Singleplayer, Multiplayer RP, and Low-VRAM Safe profiles; configure resolution (`1600x900` / `1920x1080` / `2560x1440`), hardware target (`Profile S` / `Profile X`), FSR 3 FrameGen, F3 Performance HUD, Shader Pre-Warming, and Logo Position.
- **Multi-Language Support (10 Built-In + Any Community Language):** Built-in support for **English, Finnish (`fi`), Arabic (`ar`), German (`de`), Spanish (`es`), French (`fr`), Turkish (`tr`), Polish (`pl`), Russian (`ru`), and Portuguese (`pt`)** — switchable in **Settings**. Anyone can add any other language by copying `locales/template.json` to `locales/<code>.json` next to `AudacityLauncher.exe` (or opening a Pull Request!).
- **Offline / Unreachable Detection:** Automatically detects when the Update Node or Discord backend is offline and shows an offline status screen with an option to continue offline.

---

## Quick Start

1. Download **`AudacityLauncher.exe`** from the [**Releases**](../../releases/latest) page.
2. Place `AudacityLauncher.exe` into your target directory and launch it.
3. Open the **Install** tab (or click **Install Now**) and click **Install / Sync** to pull the latest Port Build from the Update Node.
4. *(Optional for Online Multiplayer)* Click **Connect Discord** to link your Verified Account.
5. Click **LAUNCH**.

> **Optional BitTorrent Auto-Sync:** Place `aria2c.exe` next to `AudacityLauncher.exe` to download bundles directly via BitTorrent inside the launcher. Without `aria2c.exe`, the launcher automatically uses the built-in HTTPS ZIP downloader when available.

---

## Custom Update Nodes (`manifest.json`)

To host your own community Update Node, serve a JSON file matching `manifest_example.json`:

```json
{
  "version": "1.0.0",
  "notes": "Release notes shown in the launcher",
  "magnet": "magnet:?xt=urn:btih:...",
  "torrent_url": "https://example.com/bundle.torrent",
  "zip_url": "https://example.com/bundle.zip",
  "default_server": "127.0.0.1:30120"
}
```

Enter your URL under **Install → Update Node / Manifest URL**.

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
