**Language:** [English](install.md) | [Русский](../ru/install.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Installation

> [!WARNING]
> Flashing the keyboard by any method is done strictly at your own risk. The author assumes no responsibility whatsoever for hardware damage, data loss, or any other consequences.

> [!WARNING]
> Before doing anything with the keyboard, make a [full backup](backup-restore.md) (Flash + EEPROM for STM32, and for Hybrid also Flash + UICR for Nordic nRF52832).

> [!WARNING]
> Ready-made HFB images for Hybrid cannot be distributed in this repository due to proprietary Nordic Bluetooth firmware. Download the official PFU update and patch it locally with the open STM32 binary via the [HTML patcher](build.md#hybrid-local-patching) or Python script. See [why Hybrid patching is required](build.md#hybrid-local-build).

> [!TIP]
> **Key calibration is recommended after first flashing:**
> Although stable default averaged capacitive sensor thresholds are built in, calibrating all keys (60 for ANSI or 69 for JIS) for your individual PCB and domes is strongly recommended after first install. See the [VIA/DIA calibration guide](via.md#key-calibration-process) for step-by-step instructions.

DMK occupies Flash Bank 2 (`0x08010000–0x0801FFFF`). Factory Bank 1 remains intact and provides the PFU recovery interface.

## Before Flashing

Download pre-built files from [GitHub Releases](https://github.com/aroum/dmk/releases) or build an image for your model:

| Model                   | Layout        | DMK Build Flags                | Container (ID) | DMK HFB Version | Source                                                                                                         |
| ----------------------- | ------------- | ------------------------------ | -------------- | --------------- | -------------------------------------------------------------------------------------------------------------- |
| **Classic**             | ANSI (60-key) | `HHKB_CLASSIC`                 | `AHHX01`       | `A4.50`         | Ready `.hfb` (65,570 bytes)                                                                                    |
| **Classic Type-S**      | ANSI (60-key) | `HHKB_CLASSIC_TYPE_S`          | `AHHS01`       | `A8.50`         | Ready `.hfb` (65,570 bytes)                                                                                    |
| **Classic Type-S JIS**  | JIS (69-key)  | `HHKB_CLASSIC_TYPE_S,HHKB_JIS` | `AHKS01`       | `A9.50`         | Ready `.hfb` (65,570 bytes)                                                                                    |
| **Hybrid / Type-S**     | ANSI (60-key) | `HHKB_HYBRID`                  | `AHUX01`       | `A0.50`         | Patch `HHKB800_FW_A048.hfb` (282,672 bytes) — see [local Hybrid patching](build.md#hybrid-local-patching)      |
| **Hybrid / Type-S JIS** | JIS (69-key)  | `HHKB_HYBRID,HHKB_JIS`         | `AHJX01`       | `A2.50`         | Patch `HHKB820_FW_JP_A249.hfb` (282,672 bytes) — see [local Hybrid patching](build.md#hybrid-local-patching)   |

The table shows the PFU-compatible version of the resulting DMK HFB (ending in `.50`), not the DMK CalVer/commit shown in VIA/DIA. Source Hybrid templates remain stock `A0.48` (ANSI) and `A2.49` (JIS).

- **Classic / Classic Type-S (65,570 bytes):** `0x0000–0x0001` outer CRC-16/MCRF4XX over `[0x0002:]`, `0x0002–0x0003` inner CRC over STM32 `[0x0004:0x10004]`, `0x0004–0x10003` 64 KiB STM32 Bank 2 image (`0x08010000`, `0xFF`-padded), `0x10004–0x10011` 14×`0xFF`, `0x10012–0x10017` model ID, `0x10018–0x1001B` version bytes (e.g. `0A 04 05 00`), `0x1001C–0x10021` 6×`0xFF`. Built by `make_hfb.py`.
- **Hybrid / Hybrid Type-S (282,672 bytes):** `0x0000–0x0003` CRC, `0x0004–0x10003` 64 KiB STM32 image, `0x10004–0x4501F` preserved Nordic nRF52832 data and firmware, `0x45020–0x45025` model ID (`AHUX01`/`AHJX01`), `0x45026–0x45029` version bytes, `0x4502A–0x4502F` 6×`0xFF`. Patched by `hhkb_pro-flasher-patcher.html` / `patch_hybrid_hfb.py`.

> **Upgrading from an earlier DMK version.** After flashing, clear DMK settings once via **Debug → Erase DMK EEPROM and restart** in VIA/DIA. This is required when upgrading from legacy DMK1/DMK2 keymaps or separate calibration/settings records, as the compact format does not import them. Valid compact snapshots continue to load.

> [!TIP]
> Download [via.json](../../via.json) along with the firmware and load it into [VIA/DIA](via.md#loading-viajson) to configure keymaps, Rapid Trigger, calibration, and diagnostics.

> [!WARNING]
> Before flashing, make sure DIP 6 is OFF!

DMK uses a different USB ID, so **HHKB Keymap Tool** cannot flash it directly: if DMK is already installed and you use Keymap Tool, return to Bank 1 first. With the keyboard powered off (on Hybrid, also remove batteries), flip `DIP 6` to `ON`, connect power, wait for the Bank 1 USB device to appear, and return `DIP 6` to `OFF`. Keep `DIP 5` `OFF` for normal updates; `DIP 5 + DIP 6` `ON` additionally [erases recognized DMK settings in EEPROM](backup-restore.md#dip-5--dip-6) (factory calibration and PFU BT pairing records are preserved). When `DIP 6` is `OFF`, neither recovery nor EEPROM erase triggers regardless of `DIP 5`. See [DIP 6 Recovery](backup-restore.md#dip-6). Then flash the `.hfb` with the stock updater or `hhkb_flasher.py` and replug the keyboard.

> Resetting clears recognized DMK settings, keymaps, macros, combos, and user calibration. Factory sensor data and PFU Bluetooth records are preserved. After reboot, restore a compatible keymap if needed and run full user calibration. See [VIA/DIA Debug](via.md#9-debug).

If stock PFU firmware is currently running, the PFU update interface is already active: **do not use DIP 6**.

**Updating without DIP 6 (all models).** Classic and Hybrid images built with [`HHKB_PFU_CHANNEL=1`](config.md#recovery-via-and-usb) (default) keep the stock vendor interface (UsagePage `0xFF00`, Usage `0x01`, 64-byte reports) under DMK's VID/PID. On `0x02`, it replies with the EEPROM identity (model, revision, serial) and DMK version `A0.00`; on `0xE0`, it hands over to the stock Bank 1 bootloader just like PFU firmware: the vector page is preserved and Bank 1 accepts the update. The official **HHKB Keymap Tool** still cannot see the keyboard due to different VID/PID (`cafe:4014` vs PFU `0x04FE`), but third-party tools — including `hhkb_flasher.py` and the HTML flasher — detect this interface and allow updating DMK or returning to stock without `DIP 6`. Additionally, `hhkb_flasher.py` has `--via-bank1` to automatically switch running DMK into Bank 1 over VIA/DIA. All other PFU commands are rejected so DMK retains keymaps and settings. In practice, `DIP 6` is a fallback option or for updating the earliest DMK builds without `HHKB_PFU_CHANNEL` and VIA/DIA recovery.

### Paranoid Mode

When `DIP 1` is `ON` at boot, DMK disables VIA/Vial (`0xFF60`), Debug Console (`0xFF31`), and PFU channel (`0xFF00`) USB interfaces and does not start their tasks, exposing only the standard keyboard HID interface. This prevents software or websites from altering firmware, keymaps, or settings. Toggling `DIP 1` takes effect on reboot / cable replug. Set `DIP 1` to `OFF` to use VIA/DIA, Vial, or the PFU channel.

## Installation

The installation procedure is identical for Classic and Hybrid: the prepared `.hfb` container is flashed via any supported method:

1. **[HHKB Keymap Tool](#install-via-hhkb-keymap-tool)** (Official PFU updater)
2. **[DMK Flasher Utility (`hhkb_flasher.py`)](#install-via-dmk-flasher-utility)** (Cross-platform Python CLI)
3. **[Browser Flashing (HTML / WebHID)](#install-via-browser-webhid)** (Directly in a Chromium-based browser via `hhkb_pro-flasher-patcher.html`)

Or raw binaries via **[DFU and SWD](#dfu-and-swd)**.

## Installation Methods

### Install via HHKB Keymap Tool

Download [HHKB Keymap Tool](https://happyhackingkb.com/download/).

Open the matching `.hfb` in HHKB Keymap Tool and run the standard update.

After DMK installs successfully, Keymap Tool displays:

> An error occurred during writing to HHKB. Check the connection with HHKB and try again. You cannot write anything to HHKB while pressing a key.

This is expected and does **not** mean an error. By this point, Bank 1 has finished writing Bank 2 and handed over to DMK. DMK reconnects with its own USB VID/PID, which the stock PFU Keymap Tool does not recognize.

### Install via DMK Flasher Utility

`keyboards/hhkb_pro/tools/hhkb_flasher.py` communicates with the PFU Raw HID update interface (VID `0x04FE`, UsagePage `0xFF00`, Usage `0x01`) across Linux, macOS, and Windows. Current DMK builds (with `HHKB_PFU_CHANNEL=1`) can be flashed directly without manually returning to Bank 1 — just like HHKB Keymap Tool.

Check PFU device, model, and current version (keeps DMK active):

```bash
uv run --with hidapi python3 keyboards/hhkb_pro/tools/hhkb_flasher.py --info
```

Flash `.hfb` when the keyboard is already in Bank 1:

```bash
uv run --with hidapi python3 keyboards/hhkb_pro/tools/hhkb_flasher.py build/hhkb-pro-script/<firmware>.hfb
```

Switch running DMK into Bank 1 over VIA/DIA (keep `DIP 6` `OFF`) and flash `.hfb` while preserving DMK settings; if the running firmware lacks this, use `DIP 6`:

```bash
uv run --with hidapi python3 keyboards/hhkb_pro/tools/hhkb_flasher.py --via-bank1 build/hhkb-pro-script/<firmware>.hfb
```

After flashing completes, the script automatically verifies keyboard re-enumeration with DMK VID/PID (`cafe:4014`) and VIA responsiveness (disable with `--skip-verify`).

Browser and Python tools recognize hardware families rather than only fixed part numbers. Color/legend suffixes and anniversary editions such as `PD-KB800YSC` / `PD-KB800YSC1` map to Hybrid ANSI (`AHUX01`); `PD-KB820…` variants map to Hybrid JIS (`AHJX01`). Classic and Classic Type-S still require their own model's HFB. CRC, embedded DMK model, and ANSI/JIS checks remain active.

### Image Checks

By default, `hhkb_flasher.py` strictly validates the container before sending:

- **CRC-16/MCRF4XX:** verifies both outer and inner container checksums.
- **Model match:** verifies hardware model match (e.g. `AHHX01` for Classic, `AHHS01` for Type-S).
- **Reset vector:** ensures Bank 2 starts with valid ARM Cortex-M0+ stack pointer and reset vector.

Override flags (`--force`, `--skip-crc`, `--skip-model-check`) exist only for debugging/testing and are not recommended for normal use.

### Low-Level PFU HID Exchange

The HHKB firmware update protocol over USB Raw HID is fully verified on hardware:

- **`0xE0` (Enter Firmup):** transitions the keyboard into Bank 1 recovery mode.
- **`0xE1` (Firmup Start):** transmits total container size (65,570 bytes: `0x00010022` little-endian) and outer CRC-16, erasing Bank 2.
- **`0xE2` (Firmup Send):** sends 65,568 container bytes (excluding the first two CRC bytes) in 57-byte payload chunks inside 64-byte HID reports with 7-byte header `[0xAA, 0xAA, 0xE2, 0x00, len, seq_lo, seq_hi]`.
- **`0xE3` (Firmup End):** completes transfer, validates checksum on MCU, and reboots.

> [!NOTE]
> Script correctness and container format are hardware-verified: SWD readback of Bank 2 after flashing an `AHHX01` container with `hhkb_flasher.py` matched the container byte-for-byte (100%).

## Install via Browser (WebHID)

Prepared `.hfb` containers (both Classic and Hybrid) can be flashed directly from a browser without installing Python or extra tools.

For WebHID, use a Chromium-based browser such as Chrome or Edge. Firefox and Safari lack WebHID support.

To enter Bank 1 from running DMK without writing firmware, select **Enter bootloader only (DMK via VIA)**. Keep DIP 6 OFF.

1. Open [hhkb_pro-flasher-patcher.html](../../tools/hhkb_pro-flasher-patcher.html) in a Chromium-based browser (WebHID is required).
2. Connect the keyboard via USB. If DMK is already installed and lacks `HHKB_PFU_CHANNEL`, [return to Bank 1 via DIP 6](backup-restore.md#dip-6). Keep DIP 6 OFF before flashing.
3. Open **Flash keyboard** and select the `.hfb` file (ready from releases for Classic, or locally patched for Hybrid).
4. Click **Connect and flash** and grant USB/HID access in the browser prompt.
5. The page switches the device into Bank 1 recovery, pauses ~10 seconds for USB re-enumeration, prompts for the recovery interface, and writes the firmware. Do not unplug until complete.

## DFU and SWD

Flashing via ROM DFU and SWD is possible, though rarely needed (used for development and recovery). See [Backup & Restore](backup-restore.md) if required.

# Troubleshooting

If keys behave unexpectedly after flashing, try disabling [Rapid Trigger](via.md#4-rapid-trigger) in VIA/DIA or running [key calibration](via.md#key-calibration-process).

## Check USB Detection in Browser

Connect the keyboard with a USB data cable, including Hybrid (Bluetooth alone is not enough). Enter these addresses in a Chromium-based browser:

1. Open `chrome://device-log`, unplug and replug the keyboard, and look for new USB/HID entries or errors. For VIA issues, keep the log open and retry **Authorize device** in [VIA](https://www.usevia.app/).
2. Open `chrome://usb-internals` and look for **HHKB Professional** (`cafe:4014`).

**HHKB Keymap Tool does not recognize running DMK**, because DMK uses VID/PID `cafe:4014` instead of PFU `0x04FE`. This is expected; use the Bank 1 / `DIP 6` return flow above to restore the stock interface.

If the browser does not list the keyboard, check OS USB tools (**System Information → USB** on macOS, **Device Manager** on Windows, `lsusb` on Linux) and try another cable/port.

## Chromium on Linux Sees HHKB, but VIA/DIA Fails to Connect

If VIA/DIA sees **HHKB Professional** (`cafe:4014`) but the keyboard does not respond, grant Chromium access to `/dev/hidraw*`:

```bash
sudo tee /etc/udev/rules.d/70-hhkb-via.rules >/dev/null <<'EOF'
SUBSYSTEM=="hidraw", KERNEL=="hidraw*", ATTRS{idVendor}=="cafe", ATTRS{idProduct}=="4014", TAG+="uaccess"
EOF
sudo udevadm control --reload-rules
```

Replug the USB cable, refresh VIA, and select HHKB via **Authorize device**. If errors persist, check `HID` / `hidraw` entries in `chrome://device-log`.

For details on why local patching is required for Hybrid, nRF52832/Bank 1 validation, and container preparation, see the [Build Guide](build.md#why-hybrid-firmware-patching-is-required).
