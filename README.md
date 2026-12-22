# NookUI

A Dynamic Island for Windows: a small black pill at the top of your screen that expands into a media player, timer, stopwatch, file shelf and notification center.

Built on the **[Vibrance](https://github.com/project-vibrance)** engine (vibranceUI) by 59xa and the project-vibrance team.

<p align="center">
  <img src="docs/desktop.jpg" width="100%" alt="NookUI expanded on an ultrawide desktop">
</p>

<p align="center">
  <img src="docs/pill.png" width="100%" alt="The pill: artwork, visualizer and a running timer">
</p>

## Screenshots

| Player | Timer |
|:---:|:---:|
| <img src="docs/player.png" alt="Media player"> | <img src="docs/timer.png" alt="Timer"> |
| **Stopwatch** | **Shelf** |
| <img src="docs/stopwatch.png" alt="Stopwatch"> | <img src="docs/shelf.png" alt="File shelf"> |

**Liquid glass (beta)** — real refraction of what's behind the island

<p align="center"><img src="docs/liquid-glass.png" width="70%" alt="Liquid glass background"></p>

**Compact mode**

<p align="center"><img src="docs/compact.png" width="80%" alt="Compact mode"></p>

**StandBy mode** — widgets on both sides, scroll to switch

| | |
|:---:|:---:|
| <img src="docs/standby-media-calendar.png" alt="StandBy: player and calendar"> | <img src="docs/standby-timer-weather.png" alt="StandBy: timer and weather"> |
| <img src="docs/standby-stopwatch-calendar.png" alt="StandBy: stopwatch and calendar"> | |

## Features

- Media player (Spotify, YouTube, any app using Windows media controls) with artwork, visualizer, seek bar and controls
- Timer and stopwatch, with favorite durations
- Shelf: drag and drop files into the island to keep them at hand
- Banners: volume, brightness, battery, clipboard, Bluetooth devices (with 3D renders), Windows notifications
- Classic, Compact and StandBy modes (StandBy widgets: clock, calendar, weather, player, timer, stopwatch)
- Solid, Acrylic / Blur and Liquid glass (beta) backgrounds
- Full settings: placement, size, theme, accent color, language, sound effects, open-island size adapted to your screen

## Install

1. Download **`NookUI-Setup.exe`** from [Releases](https://github.com/vicaud/NookUI/releases/latest).
2. Run it and click **Install** — no administrator rights needed.
3. NookUI starts right away, and with Windows from then on.

NookUI checks for updates on launch: when a new version is out, a banner appears in the island, click it to install the update.

> Windows may show "Windows protected your PC" the first time, because the app isn't code-signed yet. Click **More info**, then **Run anyway**.

Prefer a portable version? Download the `.zip` instead, unzip it and run `NookUI.exe`.

The Liquid glass background (beta) requires administrator rights and modifies Windows' display compositor (DWM). It may conflict with some games' anti-cheat. If anything goes wrong, switch back to Acrylic / Blur.

Uninstall from Windows Settings → Apps, like any other app.

## Linux

**Easiest:** download `NookUI-x86_64.AppImage` from [Releases](https://github.com/vicaud/NookUI/releases/latest), allow it to run (right-click → Properties → Executable), then double-click it. On ARM computers, take `NookUI-aarch64.AppImage`.

**Or install it** (app menu entry, starts with your session, no sudo) by pasting this in a terminal:

```
curl -fsSL https://raw.githubusercontent.com/vicaud/NookUI/main/linux/get.sh | bash
```

Uninstall with `~/.local/share/NookUI/uninstall.sh`. Updates install in one click from the island, for both versions.

Needs Vulkan drivers, a desktop with compositing, and glibc 2.35 or newer. Recommended: Ubuntu 24.04, Linux Mint 22, a current Fedora or Arch, or newer. On Ubuntu 22.04, Linux Mint 21 and Debian 12 the app starts, but the island stayed invisible in our tests (software rendering); feedback from real machines is welcome.

X11 and Wayland sessions both work. Two limits come from Wayland itself: apps can't read other windows, so Liquid glass and blur show your wallpaper rather than the windows behind (KDE Plasma uses its own live blur), and on Sway / Hyprland dragging files in and out of the shelf is limited.

## macOS (first version)

Open **Terminal** and paste:

```
curl -fsSL https://raw.githubusercontent.com/vicaud/NookUI/main/mac/install.sh | bash
```

This downloads the latest version, puts NookUI in Applications, starts it and launches it at login, with no security warning. Universal app (Apple Silicon and Intel), macOS 13 or later. Liquid glass uses Apple's native Liquid Glass on macOS 26 (Tahoe); older versions get a classic blur.

<details><summary>Manual install</summary>

Download `NookUI-macos.zip` from [Releases](https://github.com/vicaud/NookUI/releases/latest), unzip it and move **NookUI.app** to Applications. The app isn't notarized yet, so macOS may refuse to open it: right-click NookUI.app → **Open**, then confirm. If macOS says the app is damaged, run `xattr -cr /Applications/NookUI.app` in Terminal.
</details>

## Platforms

- Windows 10 (22H2) and Windows 11
- Linux x86_64 and ARM64 (glibc 2.35+, X11 or Wayland)
- macOS 13+ (first version, Apple Silicon and Intel)

## Build

Built with LLVM-MinGW and the vibranceUI SDK:

```
cmake -S . -B build -DCMAKE_PREFIX_PATH=<path to vibranceUI SDK> -DCMAKE_TOOLCHAIN_FILE=<llvm-mingw toolchain>
cmake --build build            # Windows (LLVM-MinGW) or Linux (GCC) with the matching SDK
makensis -DSRC=<folder with NookUI.exe and its files> installer/nookui.nsi   # builds NookUI-Setup.exe
```

## Credits

- Engine: [Vibrance / vibranceUI](https://github.com/project-vibrance) by 59xa and the project-vibrance team
- Font: Inter (SIL Open Font License)
- Sounds: SoundKit, public domain (CC0) — see `assets/sounds/CREDITS.txt`
- Weather: Open-Meteo

## License

MIT — see [LICENSE](LICENSE).
