# Contributing to MSI-LX

Thank you for helping improve **MSI-LX**.

## Getting Started

1. Ensure dependencies are installed (`CMake >= 3.25`, C++20 compiler, `Qt6` Widgets & DBus, `hidapi-hidraw`).
2. Configure and build locally:
   ```bash
   cmake -B build -S . -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBEXECDIR=libexec
   cmake --build build -j"$(nproc)"
   ```
3. To verify installation paths safely without modifying your host system:
   ```bash
   DESTDIR=/tmp/msi-lx-stage cmake --install build
   ```

## Reporting Bugs

When opening an issue, please include:
- Laptop model and MSI EC firmware version (`cat /sys/devices/platform/msi-ec/fw_version` if available).
- Linux distribution, kernel version (`uname -r`), and desktop session (Wayland/X11).
- Loaded EC kernel modules (`lsmod | grep -E 'ec_sys|acpi_ec|msi_ec|msi_wmi_platform'`).
- Steps to reproduce and terminal output from `msi-lx` or D-Bus helper logs.

## Proposing Features

- Keep hardware-control changes conservative and guard EC register writes cleanly behind presence checks so unsupported MSI models are not negatively affected.
- Avoid introducing unnecessary external dependencies.

## Code & Commit Conventions

- Follow modern C++20 and Qt 6 conventions used across `src/`.
- Ensure changes build cleanly with zero compiler warnings (`cmake --build build`).
- Write clear, focused commit messages explaining the hardware or UI behavior changed.

## Hardware Testing Expectations

**MSI-LX** is currently under active development. Test experimental EC, power, or HID changes cautiously—maintainers assume no responsibility if software misbehavior bricks an IC or causes a system malfunction.

Changes touching EC offsets, fan curve scaling, CPU/RAPL power profiles, `nvidia-smi` calls, or SteelSeries HID packets must clearly specify in the pull request which laptop model and EC firmware version were physically tested, and note any parts verified only by compilation.
