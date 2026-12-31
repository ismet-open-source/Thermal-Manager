# Thermal Manager v0.3.0 — Linux C (GTK3 + Cairo)

- Realistic animated multi-tongue campfire with **rising smoke wisps**, **glowing embers**, and **height-proportional brightness**.
- Temperature readout displayed cleanly **beneath the campfire**.
- Reads up to 16 real hardware sensors from `/sys/class/thermal/thermal_zone*/temp` (or simulates 3 sensors with `--mock`).
- Separate **Monitor** and **Settings** tabs with **Dark Mode** toggle, editable **Warning / Critical / Danger** thresholds, and optional emergency auto-shutdown (**off by default**, dry-run **on by default**).
- **37 complete UTF-8 languages**: Turkish (default), Azerbaijani, Kazakh, Uzbek, Kyrgyz, Turkmen, Tatar, Japanese, Korean, Hindi, English, and major European languages.
- Clicking the window **X** minimizes to the **system tray** where the live campfire icon keeps animating. Use **Quit Completely** in **Settings** or the tray menu to exit.

## Run Prebuilt Release (No Compiler Needed)

Download `thermal-manager-linux-x86_64.tar.gz` and `thermal-manager-linux-x86_64.tar.gz.sha256` from the **Releases** page (requires GTK3 runtime):

```bash
sha256sum -c thermal-manager-linux-x86_64.tar.gz.sha256
tar -xzf thermal-manager-linux-x86_64.tar.gz
chmod +x thermal-manager-linux
./thermal-manager-linux
# Preview with simulated temperature wave:
./thermal-manager-linux --mock
```

## System Tray Note

Automated release packages are built with `make APPINDICATOR=0` so they only depend on `gtk+-3.0` and avoid missing `libayatana-appindicator3` errors. On some Wayland or modern desktop environments without legacy `GtkStatusIcon` tray support, the tray icon may not appear unless you build locally with `libayatana-appindicator3` installed (`make` detects it automatically when `APPINDICATOR=auto`).

## Build on Arch Linux

```bash
sudo pacman -S --needed base-devel gtk3 pkgconf unzip
make
./thermal-manager-linux
# Preview with simulated temperature wave:
./thermal-manager-linux --mock
```

To force a GTK3-only portable build locally, run `make APPINDICATOR=0`. To clean build outputs, run `make clean`. Optional checksum/GPG signing is available via `sign-linux.sh`.
