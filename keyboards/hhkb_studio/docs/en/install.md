**Language:** [English](install.md) | [Русский](../ru/install.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Installation

> [!WARNING]
> Early development firmware. The ANSI build has been tested on a physical keyboard. We expect the JIS build to work, and hardware verification is still pending. Before flashing, establish a way to restore stock firmware if the DMK application fails to start.

## Before Flashing

Use the packaged `.main.bin` image for PFU HID transfers. Select the image matching the board's layout (the PFU boot USB identity — `04FE:0015` on A2, `04FE:0016` on earlier revisions — does not identify the physical layout).

## Installation

### Desktop flasher (recommended)

`keyboards/hhkb_studio/tools/hhkb_studio_flasher_desktop.py` is a double-clickable flasher. PyInstaller bundles Python, hidapi and Tk, so end users install nothing:

- Download the application for your OS from [GitHub Actions](build.md#github-actions-and-releases), or build it locally using the [desktop flasher build instructions](build.md#building-the-desktop-flasher).
- Or run from source: `python3 keyboards/hhkb_studio/tools/hhkb_studio_flasher_desktop.py` (Python 3 with Tk and `hidapi`).

The app detects the running firmware: from stock it enters the bootloader automatically; from DMK it prints the `Esc` / DIP 6 steps. It flashes stock ↔ DMK in both directions and reports size, DFU suffix, CRC and percentage progress. A **Backup** tab saves `pfu-bootloader.bin`, `pfu-full-flash-with-prober.bin` and a copy of your firmware (the bootloader plus a full-flash snapshot for hard-brick recovery — the flash is captured after the prober replaces the firmware) and then restores the firmware you selected in that tab — make one before flashing.

### WebHID page

`keyboards/hhkb_studio/tools/hhkb_studio_flasher.html` flashes a `.main.bin` from Chrome/Edge with nothing to install. Its reply/timeout handling is hardened so a slow bootloader reply can't trigger a spurious timeout. Stock ↔ DMK works in both directions (WebHID needs a Chromium browser — Firefox and Safari don't support WebHID).

### Install via `firmup.py`

Both USB subcommands require the Python `hidapi` package:

- **`enter`**: requests PFU bootloader mode from stock or DMK over vendor HID.
- **`flash`**: communicates with an already active `04FE:0015`/`04FE:0016` bootloader and sends only `MAIN` (expects a standalone image with a valid Studio suffix; the stock multi-component installer is a separate input format).

DMK also requests the updater when `Esc` is held at startup, when [**DIP 6**](backup-restore.md#esc--dip-6-at-startup--fault-recovery) is `ON` at startup, after a HardFault, or after a watchdog reset caused by this firmware (Esc and DIP 6 are validated on hardware; HardFault/watchdog paths still need hardware validation). A failed application that never reaches DMK startup requires an independent recovery route.

### Paranoid Mode

When **DIP 1** is `ON` at cold boot, DMK exposes a keyboard-only USB descriptor and hides the VIA/Vial, raw-HID, and boot interfaces. While DIP 1 is `ON`, `firmup.py enter` and DIA/VIA remapping are unavailable — flip DIP 1 `OFF` and reboot, or reach the PFU bootloader via `Esc`/[DIP 6](backup-restore.md#esc--dip-6-at-startup--fault-recovery), to update or reconfigure.

### DFU and SWD

See [Backup & restore](backup-restore.md).

# Troubleshooting

- **VIA cannot see the keyboard.** Connect by USB, set [DIP 1](#paranoid-mode) to OFF, and reconnect the cable. Use Chrome or Edge for browser VIA and DIA. Import the Studio VIA definition if VIA does not detect the layout.
- **Keys or pointer behave unexpectedly.** Open VIA's **Key Tester** and check key input. For pointer and gesture settings, use the **Studio** menu and compare the current values with the defaults in [VIA/DIA](via.md). Record the layout, firmware version, and steps to reproduce. See [Debug & Diagnostics](debug.md) for available firmware diagnostics.
- **The updater cannot find the keyboard.** In the web flasher, check **Enter bootloader only** to request PFU mode without selecting or writing an image. Select the keyboard after it re-enumerates. On DMK, you can also hold the physical Esc key while reconnecting USB or boot with DIP 6 ON. If the application and bootloader are both unreachable, see [Backup & restore](backup-restore.md).
