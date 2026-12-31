# Thermal Manager v0.3.0 — Windows C (Win32 API)

- Anti-aliased layered campfire with **soft translucent smoke**, **rising sparks**, **glowing ember logs**, and **temperature-scaled brightness**.
- Flicker-free **double-buffered rendering** inside a dedicated canvas panel below a custom dark/light tab bar (replaces the overlapping `SysTabControl32` layout).
- Temperature displayed cleanly **below the campfire** with comma decimals (e.g. `45,6°C`), plus CPU load readout and threshold-based status label.
- **Monitor** and **Settings** tabs with **Dark Mode** (including dark window title bar on Windows 10/11), editable **Warning / Critical / Danger** thresholds, `+10°C / -10°C (Test)` buttons, and optional emergency auto-shutdown (**off by default**, dry-run **on by default**).
- **37 complete UTF-8 languages** (Turkic languages, Japanese, Korean, Hindi, European languages; Turkish default).
- Clicking `X` minimizes to the Windows system tray and keeps the live campfire icon animating. Use **Quit Completely** in **Settings** or the tray right-click menu to exit.

## Temperature Source Note

Windows does not expose CPU/GPU hardware temperature sensors without an external kernel driver. To remain zero-dependency and portable, the Windows edition estimates temperature from live CPU load via `GetSystemTimes()` (`36°C–84°C` plus optional test offset).

## Run Without Installing a Compiler

1. Download `ThermalManagerC.exe` (and `ThermalManagerC.exe.sha256` if you want to verify integrity) from the repository's **Releases** page.
2. Double-click `ThermalManagerC.exe`. If Windows SmartScreen warns about an unsigned publisher, choose **More info → Run anyway**.

Optional SHA-256 check in PowerShell:

```powershell
Get-FileHash .\ThermalManagerC.exe -Algorithm SHA256
```

## Build Locally (Optional)

Run `build-c.bat` with MinGW `gcc` (uses `-municode`) or MSVC `cl` installed on `PATH`. You can optionally sign a release binary with `sign-release.ps1` if you supply your own code-signing certificate.
