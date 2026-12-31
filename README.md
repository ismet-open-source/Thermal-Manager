Thermal Manager

Lightweight, low-overhead system tray thermal monitor and overheating guard written in pure C for Linux (GTK3 + Cairo) and Windows (Win32 API).

No heavy frameworks, no Electron, no bloated runtime — just crisp native utilities with a calm dark navy/slate blue interface (#0F172A / #1E293B) and a tiny footprint.

Features

Organic Animated Campfire: Multi-tongue layered flames with rising smoke wisps and ember sparks. Flame height, motion speed, and core brightness scale continuously with temperature.

Temperature Readout Below Flame: Clear numeric °C reading right beneath the campfire inside the GUI (and live °C label in the Linux GNOME top bar).

Separate Monitor & Settings Tabs: Clean tabbed layout keeping daily monitoring uncluttered.

Eye-Soothing Dark Blue Theme: Toggleable dark navy/slate blue theme (#0F172A / #1E293B) and light theme.

37 Languages Built-In: Complete UTF-8 localization table covering Turkic languages (tr, az, kk, uz, ky, tk, tt), Japanese, Korean, Hindi, English, and major European languages.

Close-to-Tray with Live Animation: Closing the window (X) minimizes Thermal Manager to the system tray / top bar while the campfire icon keeps animating.

Optional Emergency Shutdown (Safety-First): Disabled by default. Includes sustained-threshold debounce, a cancelable countdown, and a dry-run simulation mode.

Tiny Footprint: Compiled binaries are under ~250 KB with minimal CPU and RAM usage.

Repository Structure

Thermal-Manager/
├── README.md
├── .github/workflows/
│   └── build-c-windows.yml
├── thermal-manager-linux/          # Linux C + GTK3 + Cairo (+ AppIndicator for GNOME Wayland)
│   ├── Makefile
│   ├── sign-linux.sh
│   └── src/
│       ├── main.c
│       ├── campfire.c
│       ├── campfire.h
│       └── i18n.h
└── Windows Version/                # Windows C + Win32 API (zero external dependencies)
    ├── build-c.bat
    ├── sign-release.ps1
    └── src/
        ├── main.c
        ├── campfire_win.c
        ├── campfire_win.h
        └── i18n.h

Build & Run — Linux (C + GTK3)

Reads real hardware temperatures directly from /sys/class/thermal.

1. Install Dependencies

Arch Linux:

sudo pacman -S --needed base-devel gtk3 pkgconf libayatana-appindicator gnome-shell-extension-appindicator

Ubuntu / Debian / Linux Mint:

sudo apt update && sudo apt install -y build-essential libgtk-3-dev pkg-config libayatana-appindicator3-dev

Fedora:

sudo dnf install gcc make gtk3-devel pkgconfig libayatana-appindicator-gtk3-devel

2. Compile & Launch

cd thermal-manager-linux
make
./thermal-manager-linux

Preview with simulated temperature data:

./thermal-manager-linux --mock

GNOME Wayland Tray Support

Enable the AppIndicator extension once (log out and back in if needed):

gnome-extensions enable appindicatorsupport@rgcjonas.gmail.com

Optional Release Signing (Linux)

chmod +x sign-linux.sh
./sign-linux.sh thermal-manager-linux

Build & Run — Windows (C + Win32 API)

Zero external libraries — uses only standard Win32 (user32, gdi32, shell32, comctl32).

Option A: Automated Build via GitHub Actions

Open the Actions tab → Build ThermalManagerC Windows EXE.

Download the standalone ThermalManagerC.exe from Artifacts.

Option B: Build Locally on Windows

Double-click build-c.bat (auto-detects MinGW gcc or MSVC cl), or compile manually:

gcc -O2 -mwindows -municode "Windows Version/src/main.c" "Windows Version/src/campfire_win.c" -o ThermalManagerC.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lm

Note on Windows hardware sensors: Standard unprivileged Win32 APIs do not expose CPU diode temperatures on every motherboard without a kernel driver (e.g., LibreHardwareMonitor / PawnIO). The Windows edition includes a CPU-load baseline estimate plus +10°C / -10°C test controls so all flame tiers and safety warnings work immediately out of the box.

Credits

Concept, design direction & project creator: ismet-open-source

Development assistance: Built with assistance from Gemini.
