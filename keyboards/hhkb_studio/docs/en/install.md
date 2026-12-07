**Language:** [English](install.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Installation

> [!WARNING]
> Early development firmware. Before the first DMK write, complete the recovery check in the [implementation plan](implementation-plan.md). Confirm the board revision, a complete backup or an independently verified recovery route, and a standalone stock `MAIN` image for that board.

## Before Flashing

Use the packaged `.main.bin` image for PFU HID transfers. Select the image matching the board's layout (the shared PFU boot USB identity `04FE:0015` does not identify the physical layout).

## Installation

### Install via `firmup.py`

Both USB subcommands require the Python `hidapi` package:

- **`enter`**: requests PFU bootloader mode from stock or DMK over vendor HID.
- **`flash`**: communicates with an already active `04FE:0015` bootloader and sends only `MAIN` (expects a standalone image with a valid Studio suffix; the stock multi-component installer is a separate input format).

DMK also requests the updater when `Esc` is held at startup, after a HardFault, or after a watchdog reset caused by this firmware (these paths still need hardware validation). A failed application that never reaches DMK startup requires an independent recovery route.

### DFU and SWD

See [Backup & restore](backup-restore.md).

# Troubleshooting
