# Thermal Manager v0.3.0

The purpose of this application is to display the temperature of personal computers. Computers can heat up when used for long periods, which can lead to risky situations; the goal of the app is to detect rising temperatures early so that preventive measures can be taken. In the application, a campfire grows larger as the temperature increases, illustrating the level of danger.

Creator: ismet-open-source

## Download (No Compiler Needed)

Prebuilt binaries for both Windows and Linux are published automatically via GitHub Actions on the **Releases** page:

* **Windows (x64):** Download `ThermalManagerC.exe` (and optionally `ThermalManagerC.exe.sha256`), then double-click to run. Because release builds are unsigned unless signed with a personal certificate, Windows SmartScreen may show an "Unknown publisher" warning (**More info → Run anyway**).
* **Linux (x86_64):** Download `thermal-manager-linux-x86_64.tar.gz` (and optionally `.sha256`), extract, and run:
  ```bash
  tar -xzf thermal-manager-linux-x86_64.tar.gz
  chmod +x thermal-manager-linux
  ./thermal-manager-linux
  # Preview with simulated sensors:
  ./thermal-manager-linux --mock
  ```
  Requires the GTK3 runtime installed on your system.

## Windows vs. Linux

| Feature | Windows (`Windows Version/`) | Linux (`thermal-manager-linux/`) |
|---|---|---|
| Temperature source | Estimated from CPU load (`GetSystemTimes()`) — no kernel driver needed | Real hardware sensors (`/sys/class/thermal/thermal_zone*/temp`, up to 16) |
| Test simulation | `+10°C (Test)` and `-10°C (Test)` buttons | `--mock` command-line flag |
| Renderer | Custom anti-aliased double-buffered software renderer over Win32 GDI | GTK3 + Cairo vector rendering |
| Thresholds | Editable Warning / Critical / Danger (`40–100°C`, `50–110°C`, `60–120°C`) | Editable Warning / Critical / Danger (`40–100°C`, `50–110°C`, `60–120°C`) |
| Languages | 37 complete UTF-8 languages (Turkish default) | 37 complete UTF-8 languages (Turkish default) |
| Tray behavior | Clicking `X` minimizes to system tray with live flame icon | Clicking `X` minimizes to system tray with live flame icon |

## Safety Defaults

* No network access or telemetry.
* Emergency auto-shutdown is **disabled by default**, and **dry-run mode is enabled by default**.
* To exit completely instead of minimizing to the tray, use **Quit Completely** in the **Settings** tab or the tray right-click menu.

## Repository Layout

* `.github/workflows/` — Automated Windows + Linux builds and GitHub Releases publishing.
* `Windows Version/` — Win32 C source code, `build-c.bat`, `sign-release.ps1`, and Windows README.
* `thermal-manager-linux/` — GTK3 + Cairo C source code, `Makefile`, `sign-linux.sh`, and Linux README.

## Important Note

Redistributing Thermal Manager as closed-source software is not permitted. You are welcome to fork, modify, improve, and redistribute the project, provided that it remains open-source and complies with the project's license.

## License

Thermal Manager is licensed under the GNU General Public License v3.0 (GPL-3.0).

You are free to use, study, modify, fork, and redistribute this project under the terms of the GPL-3.0 license.

Modified and redistributed versions must comply with the same license requirements.

See the `LICENSE` file for the full license text.
