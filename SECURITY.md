# Security Policy

## Privilege Model

`msi-lx` runs unprivileged in the user session. Hardware actions that require root permissions—direct EC reads/writes (`/sys/kernel/debug/ec/ec0/io` or `/dev/ec`), `msi-ec` sysfs updates, CPU online masks, Intel RAPL power limits, governor settings, and PCI/`nvidia-smi` control—are executed by the system D-Bus daemon `msi-lx-helper` (`org.msilx.Helper`).

## Reporting a Vulnerability

If you discover a privilege escalation risk, unsafe D-Bus method/input handling, or unsafe sysfs/EC write vulnerability in **MSI-LX**:

1. **Do not** open a public GitHub issue with exploit details.
2. Use GitHub's **Private Vulnerability Reporting** ("Report a vulnerability" on the repository's **Security** tab), or contact the maintainer directly via GitHub.
3. Include a clear description of the affected file (`src/helper/*`, D-Bus policy/service config, etc.), reproduction steps, and potential impact.

Please allow reasonable time to validate and patch the issue before public disclosure.
