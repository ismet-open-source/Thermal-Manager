# Thermal Manager v0.2.0 — Linux C (GTK3)

- Realistic animated multi-tongue campfire with **rising smoke wisps**, **glowing embers**, and **height-proportional brightness** (no cartoon triangles).
- Temperature readout displayed cleanly **beneath the campfire**.
- Separate **Monitor** and **Settings** tabs with **Dark Mode** toggle.
- **37 complete UTF-8 languages**: Turkish, Azerbaijani, Kazakh, Uzbek, Kyrgyz, Turkmen, Tatar, Japanese, Korean, Hindi, English, and major European languages.
- Clicking the window **X** minimizes to the **system tray** where the live campfire icon **keeps animating**.

## Build on Arch Linux

```bash
sudo pacman -S --needed base-devel gtk3 pkgconf unzip
make
./thermal-manager-linux
# Preview with simulated temperature wave:
./thermal-manager-linux --mock
```
