**Language:** [English](install.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Installation

> [!WARNING]
> Early development firmware. Before the first DMK write, complete the recovery check in the [implementation plan](implementation-plan.md). Confirm the board revision, a complete backup or an independently verified recovery route, and a standalone stock `MAIN` image for that board.

## Before Flashing

Use the packaged `.main.bin` image for PFU HID transfers. Select the image matching the board's layout (the PFU boot USB identity — `04FE:0015` on A2, `04FE:0016` on earlier revisions — does not identify the physical layout).

## Installation

### Desktop flasher (recommended)

`keyboards/hhkb_studio/tools/studio_flasher_gui.py` is a double-clickable flasher. PyInstaller bundles Python, hidapi and Tk, so end users install nothing:

- Build it with `keyboards/hhkb_studio/tools/build_flasher.sh` on the target OS (macOS `.app`, Windows `.exe`, Linux binary) — see [Build](build.md).
- Or run from source: `python3 keyboards/hhkb_studio/tools/studio_flasher_gui.py` (Python 3 with Tk and `hidapi`).

The app detects the running firmware: from stock it enters the bootloader automatically; from DMK it prints the `Esc` / DIP 6 steps. It flashes stock ↔ DMK in both directions and reports size, DFU suffix, CRC and percentage progress. A **Backup** tab saves `pfu-bootloader.bin`, `pfu-full-flash-with-prober.bin` and a copy of your firmware (the bootloader plus a full-flash snapshot for hard-brick recovery — the flash is captured after the prober replaces the firmware) and then restores the firmware you selected in that tab — make one before flashing.

### WebHID page

`keyboards/hhkb_studio/tools/studio-flasher.html` flashes a `.main.bin` from Chrome/Edge with nothing to install. Its reply/timeout handling is hardened so a slow bootloader reply can't trigger a spurious timeout. On macOS the 92 KB stock image can still stall (a Chromium/IOKit race outside the page's control; Firefox and Safari do not support WebHID), so use the desktop app or `firmup.py` for stock images there; DMK-sized images work everywhere.

### Install via `firmup.py`

Both USB subcommands require the Python `hidapi` package:

- **`enter`**: requests PFU bootloader mode from stock or DMK over vendor HID.
- **`flash`**: communicates with an already active `04FE:0015`/`04FE:0016` bootloader and sends only `MAIN` (expects a standalone image with a valid Studio suffix; the stock multi-component installer is a separate input format).

DMK also requests the updater when `Esc` is held at startup, when `SW2` **DIP 6** is `ON` at startup, after a HardFault, or after a watchdog reset caused by this firmware (Esc and DIP 6 are validated on hardware; HardFault/watchdog paths still need hardware validation). A failed application that never reaches DMK startup requires an independent recovery route.

> [!NOTE]
> **Paranoid Mode** (`SW2` DIP 1 `ON`, sampled at cold boot) exposes a keyboard-only USB descriptor and hides the VIA/VIAL, raw-HID and boot interfaces. While DIP 1 is `ON`, `firmup.py enter` and DIA/VIA remapping are unavailable — flip DIP 1 `OFF` and reboot, or reach the PFU bootloader via `Esc`/DIP 6, to update or reconfigure.

### DFU and SWD

See [Backup & restore](backup-restore.md).

# Troubleshooting
