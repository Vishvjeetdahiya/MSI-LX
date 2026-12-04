# MSI-LX

**Advanced MSI Laptop Control for Linux.**

MSI-LX is a native Qt 6 desktop application and privileged system D-Bus daemon for managing performance profiles, fan curves, CPU core topology, device toggles, and SteelSeries per-key RGB keyboard lighting on MSI laptops running Linux.

> [!WARNING]
> **Project Status: Under Active Development (Experimental)**
>
> **MSI-LX** is currently in its development phase and performs direct, privileged writes to low-level hardware interfaces (Embedded Controller registers, fan tables, CPU/RAPL power limits, GPU power/clock states, and SteelSeries USB HID packets).
>
> **Use strictly at your own risk.** If this software misbehaves, bricks an IC/controller/firmware, or causes your computer to malfunction or suffer hardware/data damage, the authors, maintainers, and contributors are **not responsible or liable**.

---

## Features

- **Hardware Performance Profiles**
  Four selectable profiles (**Battery Saver**, **Balanced**, **Performance**, and **AI Mode**) coordinating `msi-ec` shift modes, Intel RAPL power limits (`PL1`/`PL2`), `intel_pstate` governors/EPP/Turbo control, online CPU thread masks, and NVIDIA dGPU power/clock state.
- **Custom Fan Curves & Thermal Control**
  - Interactive 7-point monotone cubic spline editor (`FanCurveWidget`) for independent **CPU** and **GPU** fan curves over `0–100 °C` and `0–150%` duty.
  - Closed-loop 1-second controller (`Operate::tickCustomFanCurves`) evaluating the exact displayed spline against live EC CPU/GPU temperatures with instant upward ramp, asymmetric cooldown smoothing, and anti-hunt hysteresis—even while minimized to the system tray.
  - Live `°C / % / RPM` operating point readout (`msi_wmi_platform` hwmon with EC tachometer fallback).
  - Keeps high-temperature EC slots (`5–6`) armed as hardware thermal failsafes and restores full 7-point hardware tables on suspend, quit, or when disabling custom curves.
  - Automatically isolates custom fan curves from power-mode switches when enabled; uses EC `Silent` (`0x1D`) in Battery Saver and `Auto` (`0x0D`) in other profiles when disabled.
  - Dedicated **Cooler Boost** toggle in the UI and system tray menu.
- **CPU Core Management**
  - Per-thread online/offline controls (`cpu0`–`cpu21`) with live active thread counter.
  - Quick **Drop P-Cores** and **All Online** actions, plus optional UPower AC/DC monitoring (`PowerMonitor`) to offline P-cores on battery and restore them on AC.
- **Device & Chassis Controls**
  - **Chassis Light** control (EC register `0x2C`, bit `0x10`) decoupled from power profile switches.
  - Hardware **Webcam** toggle (via `msi-ec`) and **USB Power Share** toggle (EC `0xBF`).
- **Per-Key RGB Keyboard & Per-Key Studio**
  - Direct SteelSeries USB HID (`0x1038:0x1122`) lighting engine with `evdev` reactive keypress & brightness hotkey support.
  - Built-in modes: `Static (0% CPU)`, `Reactive Typing`, `Rainbow Wave`, `Rainbow Vortex`, `Liquid Plasma`, `Shockwave Ripple`, `Inferno Firestorm`, `Matrix Digital Rain`, `Aurora Borealis`, `Cosmic Starlight`, and `Off`.
  - **Per-Key Studio** (`PerKeyStudioDialog`) with interactive full-keyboard selection, 19 presets, live preview, firmware persistence, and custom JSON mode profiles.
- **Sleep / Wake Recovery & System Tray**
  - Listens to `org.freedesktop.login1.Manager::PrepareForSleep` (plus a timer fallback) to pause animations/loops, restore safe hardware states before suspend, and re-apply the active profile, fan mode, chassis light, and keyboard lighting after resume.

---

## Supported Hardware & Current Limitations

### Tested Hardware
- **MSI Stealth 14 AI Studio** (EC firmware `14K2EMS1.105`, 22-thread Intel Core Ultra topology, NVIDIA RTX dGPU at PCI `0000:01:00.0`, SteelSeries Per-Key RGB controller `1038:1122`).

### Compatibility Scope & Caveats
- General EC telemetry and controls depend on the Linux [`msi-ec`](https://github.com/BeardOverflow/msi-ec) driver and/or writable ACPI Embedded Controller access (`ec_sys` with `write_support=1` or `acpi_ec`).
- Do **not** assume all MSI laptop generations are tested. EC register offsets (`0x2C`, `0x68`–`0x98`, `0xBF`, `0xC8`–`0xCB`, `0xD2`, `0xD4`, `0xFD`–`0xFE`), 22 logical CPU thread assumptions (`cpu0`–`cpu21`), PCI device path (`0000:01:00.0`), and HID keyboard protocol packets are hardware-specific and may vary or be unsupported on other models.

---

## Screenshots

> Screenshots for the Overview, Fan Curve Editor, Per-Key Studio, and Keyboard tabs can be placed under `docs/screenshots/` in future releases.
>
> | Overview & Profiles | Custom Fan Curve Editor | Per-Key RGB Studio |
> |---|---|---|
> | _Placeholder (`docs/screenshots/overview.png`)_ | _Placeholder (`docs/screenshots/fan-curve.png`)_ | _Placeholder (`docs/screenshots/per-key-studio.png`)_ |

---

## Architecture

```mermaid
flowchart TD
    GUI["msi-lx (Qt 6 Widgets, Unprivileged)"]
    Operate["Operate + FanCurveWidget"]
    Power["PowerMonitor (UPower D-Bus)"]
    RGB["KlcController + KlcWorker (HIDAPI + evdev)"]
    Daemon["msi-lx-helper (Root D-Bus: org.msilx.Helper)"]
    EC["EC (/dev/ec or /sys/kernel/debug/ec/ec0/io)"]
    MsiEc["msi-ec (/sys/devices/platform/msi-ec)"]
    Sysfs["Linux sysfs (RAPL, cpufreq, cpu online, PCI PM) & nvidia-smi"]

    GUI --> Operate
    GUI --> Power
    GUI --> RGB
    Operate -->|org.msilx.Control / org.msilx.MsiEc| Daemon
    Daemon --> EC
    Daemon --> MsiEc
    Daemon --> Sysfs
```

`msi-lx` runs unprivileged in the user session. Privileged EC register reads/writes, CPU online masks, Intel RAPL limits, governor/EPP tweaks, `msi-ec` sysfs controls, and `nvidia-smi`/PCI power calls are delegated over the system D-Bus to `msi-lx-helper` (`org.msilx.Helper`).

---

## Prerequisites & Dependencies

### Build Dependencies
- CMake `>= 3.25`
- C++20 compiler (`g++` or `clang++`)
- `pkg-config`
- Qt 6 (`>= 6.4`): `Widgets` and `DBus`
- `hidapi-hidraw` development library

**Arch Linux:**
```bash
sudo pacman -S --needed base-devel cmake qt6-base hidapi pkgconf
```

**Ubuntu / Debian:**
```bash
sudo apt install build-essential cmake pkg-config qt6-base-dev libhidapi-dev
```

### Runtime & Kernel Interfaces
- **`ec_sys` kernel module** (with `write_support=1`) or **`acpi_ec`** for direct EC register access (`/sys/kernel/debug/ec/ec0/io` or `/dev/ec`).
- **`msi-ec` kernel module** (`/sys/devices/platform/msi-ec`) for shift mode, webcam toggle, Cooler Boost, and `msi-ec` metadata.
- **`msi_wmi_platform`** (optional, Linux kernel hwmon) for direct `fan1_input` / `fan2_input` RPM readings (otherwise computed from EC tachometer registers).
- **NVIDIA drivers + `nvidia-smi`** (optional, for dGPU power limits and clock control).
- **UPower** & **`systemd-logind`** on the system D-Bus for charger state monitoring and sleep/wake notifications.

---

## Building and Installing

```bash
git clone https://github.com/Vishvjeetdahiya/MSI-LX.git
cd MSI-LX
cmake -B build -S . -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBEXECDIR=libexec
cmake --build build -j"$(nproc)"
```

### System Installation (including Helper Daemon & D-Bus Config)

Installing system-wide configures the `msi-lx-helper` D-Bus service (`org.msilx.Helper`), desktop entry, and `ec_sys` module configuration:

```bash
sudo cmake --install build
sudo systemctl reload dbus
sudo modprobe ec_sys write_support=1
```

If your distribution stores helper binaries under `/usr/lib` instead of `/usr/libexec`, adjust `-DCMAKE_INSTALL_LIBEXECDIR=lib` (CMake automatically writes the matching `Exec=` path into `/usr/share/dbus-1/system-services/org.msilx.Helper.service`).

Launch the application:
```bash
msi-lx
```

### Migrating from `MControlCenter`

On first launch, if `~/.config/MSI-LX.conf` does not exist yet and `~/.config/MControlCenter.conf` is present, **MSI-LX** automatically copies your saved hardware profile, fan curves, chassis light preference, and Per-Key Studio RGB presets into `~/.config/MSI-LX.conf` (leaving your existing file intact).

---

## Permissions & Device Access

- **EC & System Controls:** Handled cleanly by the root D-Bus daemon `/usr/libexec/msi-lx-helper` using `/usr/share/dbus-1/system.d/msi-lx-helper.conf`. The GUI itself never needs to be launched with `sudo`.
- **Per-Key RGB HID (`0x1038:0x1122`):** Your user needs read/write access to the SteelSeries `/dev/hidraw*` node. Add a udev rule such as:
  ```udev
  # /etc/udev/rules.d/99-msi-lx-keyboard.rules
  KERNEL=="hidraw*", ATTRS{idVendor}=="1038", ATTRS{idProduct}=="1122", MODE="0660", TAG+="uaccess"
  ```
  Then reload rules:
  ```bash
  sudo udevadm control --reload-rules && sudo udevadm trigger
  ```
- **Reactive Typing & Brightness Hotkeys:** Uses Linux `evdev` (`/dev/input/event*`), which typically requires membership in the `input` group (`sudo usermod -aG input "$USER"` and re-login).

---

## Troubleshooting

- **Fan curves, EC values, or hardware tabs stay disabled:**
  Check that `ec_sys` is loaded with write support:
  ```bash
  cat /sys/module/ec_sys/parameters/write_support
  ```
  If `N` or missing, reload with `sudo modprobe -r ec_sys && sudo modprobe ec_sys write_support=1`. Note that kernels booted with Secure Boot Lockdown often block `ec_sys` debugfs writes; in that case an out-of-tree `acpi_ec` or `msi-ec` module may be required.
- **`org.msilx.Helper` D-Bus service fails to activate:**
  Ensure `msi-lx-helper` was installed with `sudo cmake --install build` and D-Bus reloaded (`sudo systemctl reload dbus`), or check `journalctl -u dbus`.
- **Keyboard RGB does not update:**
  Verify `/dev/hidraw*` permissions for vendor `1038` product `1122`, and ensure no other user RGB daemon is holding the HID interface.

---

## Known Limitations

- CPU core controls and governors assume up to 22 threads (`cpu0`–`cpu21`) with `intel_pstate`.
- dGPU power/runtime PM targets PCI address `0000:01:00.0` and invokes `nvidia-smi` synchronously in the helper with a minimum `40W` floor.
- `Balanced` / `Battery Saver` tray/UI tooltips retain legacy strings from upstream UI layouts in some places while applying the configured code-level limits.

---

## Contributing

Contributions, bug reports, and hardware verification notes are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) before opening a pull request.

## Security

Because `msi-lx-helper` runs as `root` on the system D-Bus, please review [SECURITY.md](SECURITY.md) before reporting security issues.

## Acknowledgements

- Derived from [MControlCenter](https://github.com/dmitry-s93/MControlCenter) by Dmitry (`dmitry-s93`) and contributors.
- Relies on the Linux [`msi-ec`](https://github.com/BeardOverflow/msi-ec) kernel module.

## License

Licensed under the **GNU General Public License v3.0 (GPL-3.0)**. See [LICENSE](LICENSE) for the full text.

## Disclaimer & Limitation of Liability

**MSI-LX is currently under active development** and should be treated as experimental software. Because it performs direct, privileged writes to Embedded Controller (EC) registers, fan tables, CPU core/power limits, GPU power states, and SteelSeries HID interfaces, bugs, hardware revisions, or unexpected firmware differences may cause unstable behavior, system crashes, bricked ICs/controllers, or hardware malfunctions.

By building, installing, or running **MSI-LX** (`msi-lx` or `msi-lx-helper`), you acknowledge and agree that:
- The software is provided **"AS IS"**, without warranty of any kind, express or implied, as set out in Sections 15 and 16 of the [GNU General Public License v3.0](LICENSE).
- The authors, maintainers, and contributors are **not responsible or liable** for any software misbehavior, bricked IC or firmware, overheating, hardware damage, data loss, or computer malfunction resulting from the use or misuse of this project.
- You assume all risks associated with modifying EC registers, power limits, fan speeds, and device states on your system.

MSI, Micro-Star International, Stealth, Cooler Boost, and SteelSeries are trademarks of their respective owners. **MSI-LX** is an independent, community-maintained open-source project and is not affiliated with, endorsed by, or supported by MSI or SteelSeries.
