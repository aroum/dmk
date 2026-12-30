**Language:** [English](backup-restore.md) | [Русский](../ru/backup-restore.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Backup & restore

> [!WARNING]
> Back up Flash, EEPROM, and Option Bytes before doing anything else. EEPROM holds per-board factory thresholds and settings; do not copy EEPROM between keyboards.

## Memory

### Memory Map

The main microcontroller of HHKB Classic and Hybrid keyboards is **STMicroelectronics STM32L072RBT6** (ARM Cortex-M0+, LQFP64, 128 KB Flash, 20 KB SRAM, 6 KB internal EEPROM).

| Region                    | Address Range                       | Classic Purpose                                                | Hybrid Purpose                                                         |
| :------------------------ | :---------------------------------- | :------------------------------------------------------------- | :--------------------------------------------------------------------- |
| **Bank 1**                | `0x08000000–0x0800FFFF` (64 KB)     | Factory PFU Bootloader                                         | Factory PFU Bootloader (controls both STM32 and nRF52832 over SPI)     |
| **Bank 2**                | `0x08010000–0x0801FFFF` (64 KB)     | Application firmware (stock A4.xx / A8.xx or DMK)              | Application firmware (stock A0.xx / A2.xx or DMK)                      |
| **Bank 3 / Reserved**     | `0x08020000–0x0802FFFF` (64 KB)     | Unused in current PFU layout                                   | Unused in current PFU layout                                           |
| **Internal EEPROM**       | `0x08080000–0x080817FF` (6 KB)      | Factory calibration, Bank 2 flags                              | Factory calibration, Bank 2 and Bluetooth flags                        |
| ↳ _Bank 2 Status Flags_   | `0x08080348` and `0x08080370`       | Status (`0x01` = corrupt) and 2-byte Bank 2 tag CRC            | Hybrid uses `0x08080360 = 0x01` to permit Bank 2 boot                  |
| ↳ _Matrix Calibration_    | `0x08081000–0x080812FF`             | Factory EC baselines and thresholds                            | Factory thresholds (structure differs)                                 |
| ↳ _User DMK Data_         | Fragmented, 1,772 bytes             | Compressed snapshots: calibration, keymaps, macros, combos     | Same format plus Hybrid power/button/indicator settings                |
| **Option Bytes**          | `0x1FF80000–0x1FF8001F` (32 bytes)  | Readout protection (RDP Level 0/1) and boot config             | Readout protection (RDP Level 0/1) and boot config                     |

In HHKB Hybrid, the Bluetooth radio subsystem runs on a separate **Taiyo Yuden EYSHCNZWZ** ([Datasheet](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf)) or **Kaga FEI EC2832** module based on **Nordic Semiconductor nRF52832** (ARM Cortex-M4F @ 64 MHz, 512 KB Flash, 64 KB RAM):

| nRF52832 Memory Region    | Address Range           | Size    | Purpose                                                                |
| :------------------------ | :---------------------- | :------ | :--------------------------------------------------------------------- |
| **MBR & SoftDevice**      | `0x00000000–0x00025FFF` | ~152 KB | System Bluetooth Low Energy stack (Nordic S132)                        |
| **Application (PFU)**     | `0x00026000–0x0005BFFF` | ~216 KB | Main Bluetooth application (SPI handler, HID profile, BLE management)  |
| **Flash Data Storage**    | `0x0005C000–0x00073FFF` | ~96 KB  | Bluetooth pairing keys, host profiles, and parameters                  |
| **Bootloader PFU**        | `0x00074000–0x0007DFFF` | ~40 KB  | Update bootloader (verifies images when flashing via STM32 Bank 1)     |
| **MBR Params / Settings** | `0x0007E000–0x0007FFFF` | 8 KB    | System Bootloader settings and DFU flags                               |
| **UICR**                  | `0x10001000–0x10001FFF` | 4 KB    | Configuration registers (Bootloader address `0x10001014`, reset pins)  |

### Classic and Hybrid EEPROM Differences

The available full EEPROM backup (`hhkb-eeprom.bin`, 6,144 bytes; paired Flash identifies **PD-KB401W**) is Classic. No separate complete Hybrid EEPROM dump was found, so the Hybrid column below is based on stock A0.48 reverse engineering in [l3tnun/hhkb_hybrid](https://github.com/l3tnun/hhkb_hybrid), not a byte-for-byte comparison of two backups.

| Region                  | Available Classic Backup                                                                             | Hybrid A0.48 EEPROM Map                                        |
| ----------------------- | ---------------------------------------------------------------------------------------------------- | -------------------------------------------------------------- |
| `0x08080380–0x0808047F` | All zero                                                                                             | Bluetooth pairing log: 16 × 16 bytes                           |
| `0x08080700–0x08080CFF` | All zero                                                                                             | Stock keymap table B, 1,536 bytes                              |
| `0x08081400–0x080816FF` | All zero                                                                                             | Second part of stock keymap table A, 768 bytes                 |
| `0x08081000–0x080812FF` | Per-board non-zero sensor tables                                                                     | Per-board sensor/calibration tables; board-specific data kept  |
| Recovery fields         | Backup has `0x348=0`, `0x360=1`, CRC bytes at `0x370=07 DE`; DMK Classic edits `0x348` and CRC       | DMK Hybrid clears Bank 2 boot-enable byte at `0x360`           |

The **DMK** compressed record format is identical for Classic and Hybrid with the same matrix geometry. Hybrid power, button, and LED settings are packed into reserved fields and do not need a separate EEPROM region. ANSI and JIS use different ownership IDs and calibration geometry. A zeroed region on Classic does not mean free space on Hybrid; never copy a Classic EEPROM backup onto Hybrid.

## Backup

### DFU

STM32 System ROM DFU is a separate mode independent of DMK, Bank 1, or Bank 2. It works without a debugger.

#### Activating DFU

1. Disassemble the keyboard and remove the metal shield from the back of the controller PCB.
2. While plugging in USB, short the **right-side pads of resistors R6 and R85** with tweezers or a jumper. This pulls BOOT0 high and starts the STM32 system bootloader. Determine "right-side" from the photo below rather than arbitrary board orientation; verify markings and pads before shorting.
3. The LED lights up orange. Verify USB enumeration: STM32 DFU usually appears as `0483:df11`, then remove the jumper.

![R6 and R85 pads for entering ROM DFU](https://i.imgur.com/oTwQLPg.jpeg)

Check device detection:

```bash
dfu-util -l
```

#### Back up with DFU

```bash
dfu-util -a 0 -s 0x08000000:131072 -U hhkb-flash-full.bin
dfu-util -a 2 -s 0x08080000:6144 -U hhkb-eeprom.bin
dfu-util -a 1 -s 0x1FF80000:32 -U hhkb-option-bytes.bin
```

### SWD / J-Link

The SWD debug interface on STM32L072 remains active when readout protection is disabled (`RDP Level 0`). HHKB Classic and Hybrid PCBs provide a 5-pad debug header near the MCU and main ribbon connector (`CN3`).

#### SWD Pads

Five SWD pads beside `CN3` are arranged in two rows:

```text
top row:     GND | RST | VCC
bottom row:      CLK | DIO
```

Count pads from left to right with **CN3** at the bottom and its key notch facing down:

| Pad Position (left to right) | Signal     | Purpose                    | J-Link Header (20-pin)      |
| :--------------------------- | :--------- | :------------------------- | :-------------------------- |
| **1 (far left)**             | `SWDIO`    | Bidirectional data line    | Pin 7 (`TMS / SWDIO`)       |
| **2**                        | `SWCLK`    | Debug clock                | Pin 9 (`TCK / SWCLK`)       |
| **3**                        | `NRST`     | Hardware reset             | Pin 15 (`nRESET`)           |
| **4**                        | `GND`      | Ground                     | Pin 4, 6, 8, 10... (`GND`)  |
| **5 (far right)**            | `3V3 / VT` | Reference voltage (3.3 V)  | Pin 1 (`VTref`)             |

#### Back up with SWD

The `backup_jlink.sh` script dumps Flash, EEPROM, and Option Bytes via `JLinkExe`:

```bash
./keyboards/hhkb_pro/tools/backup_jlink.sh
```

Parameters:
- Argument 1: output directory path (default `backups/YYYYMMDD-HHMMSS`).
- `JLINK_EXE`: path to `JLinkExe` (default searched in `PATH`).
- `JLINK_DEVICE`: target MCU (default `STM32L072RB`).
- `JLINK_SPEED`: interface speed in kHz (default `1000`).

#### Nordic nRF52832 Backup (Hybrid Only)

On HHKB Hybrid, in addition to `CN3` for STM32, a separate SWD interface is provided for **Nordic nRF52832** (`CN6` / test pads near the module):

- **VDD (3.3V):** `VTref` (Pin 1 J-Link)
- **GND:** `GND` (Pin 4 J-Link)
- **SWDIO:** Module Pin 15 (`P0.19`) / matching CN6 pad → `TMS/SWDIO` (Pin 7 J-Link)
- **SWCLK:** Module Pin 16 (`P0.20`) / matching CN6 pad → `TCK/SWCLK` (Pin 9 J-Link)
- **RESET:** `P0.21` (Module Pin 17) → `nRESET` (Pin 15 J-Link)

> [!NOTE]
> To read Flash and UICR from nRF52832, make sure the keyboard is powered via USB-C or batteries (stable 3.3 V on the module).

```bash
JLinkExe -device NRF52832_XXAA -if SWD -speed 4000 -autoconnect 1 -CommandFile /dev/stdin << 'EOF'
savebin nrf52832-flash.bin, 0x00000000, 0x80000
savebin nrf52832-uicr.bin, 0x10001000, 0x1000
exit
EOF
```

Or via `nrfjprog` (from Nordic nRF Command Line Tools):

```bash
nrfjprog -f nrf52 --readcode nrf52832-flash.hex
nrfjprog -f nrf52 --readuicr nrf52832-uicr.hex
```

## Restore

### VIA / DIA

In **Debug**, two actions are available:
- **Erase DMK EEPROM and restart** — clears DMK settings in EEPROM without reflashing.
- **Return to stock Bank 1** — enters stock Bank 1 to return to official PFU firmware.

### Script

[hhkb_flasher.py](../../tools/hhkb_flasher.py) supports `--via-bank1` to switch running DMK into Bank 1 and flash a stock `.hfb`:

```bash
python3 keyboards/hhkb_pro/tools/hhkb_flasher.py --via-bank1 path/to/stock.hfb
```

### DIP 6

`DIP 6` recovery is enabled by default for Classic and Hybrid, including ANSI and JIS, and has been verified on hardware. Return `DIP 6` to `OFF` after entering Bank 1.

With `HHKB_SW6_REBOOT_TO_BANK1=1`, booting DMK with `DIP 6` `ON` invalidates Bank 2, erases its first 128-byte vector page, and resets the MCU into Bank 1. Because the initial stack pointer and reset vector are erased, Bank 1 stays in recovery mode across power cycles until a full compatible firmware image is flashed again via PFU updater, DFU, or SWD.

### DIP 5 + DIP 6

For normal updates preserving DMK settings, use **DIP 5 OFF + DIP 6 ON**. With **DIP 5 ON + DIP 6 ON**, boot first clears recognized DMK records in EEPROM, then performs normal Bank 1 entry. Both switches must stay `ON` through the debounce window; `DIP 5` alone erases nothing.

| DIP 5 | DIP 6 | Recovery / Erase Action                                |
| --- | --- | ------------------------------------------------------ |
| OFF | OFF | Normal DMK boot; no EEPROM erase and no Bank 1 entry   |
| ON  | OFF | Normal DMK boot; no EEPROM erase and no Bank 1 entry   |
| OFF | ON  | Enter Bank 1 while preserving DMK settings             |
| ON  | ON  | Erase recognized DMK records, then enter Bank 1        |

1. Unplug USB; on Hybrid, also remove batteries for a full MCU power cycle.
2. Set `DIP 5` and `DIP 6` ON, then connect USB.
3. Do not disconnect power until the PFU Bank 1 USB device appears. Then return `DIP 6` to `OFF` and `DIP 5` to normal before flashing.

This removes DMK-owned compressed slots, ownership header, legacy DMK1/DMK2 keymap records, and DMK settings/calibration records. Factory sensor tables, PFU Bluetooth pairing log, model/version metadata, and Nordic nRF52832 firmware are preserved.

On an EEPROM write error, Bank 2 is neither invalidated nor erased: boot halts and `hhkb_recovery_flash_error` records `0x40000000` for SWD inspection.

### DFU

> [!CAUTION]
> Restore a full image only from a backup of the exact same board.

```bash
# Application firmware only (Bank 2)
dfu-util -a 0 -s 0x08010000:leave -D hhkb-bank2.bin

# Only if needed, from the same board:
dfu-util -a 0 -s 0x08000000:leave -D hhkb-flash-full.bin
dfu-util -a 2 -s 0x08080000 -D hhkb-eeprom.bin
```

Re-flashing `Option Bytes` over DFU is normally unnecessary; touch them only when explicitly resetting configuration. Reboot the device and re-install the metal shield afterward.

### SWD / J-Link

> [!CAUTION]
> Restore `EEPROM` and `Option Bytes` **only** from a backup of the exact same board.

```text
connect
loadbin hhkb-flash-full.bin, 0x08000000
loadbin hhkb-eeprom.bin, 0x08080000
r
g
exit
```

Application firmware Bank 2 only:

```text
connect
loadbin build/hhkb-pro-script/dmk_hhkb_pro_stm32l072.bin, 0x08010000
r
g
exit
```

#### Nordic nRF52832 Restore (Hybrid Only)

> [!CAUTION]
> Ensure you are restoring `nrf52832-flash.bin` from the exact same keyboard (or a compatible donor), as erasing nRF52832 Flash removes existing Bluetooth pairing keys.

```bash
# Via JLinkExe
JLinkExe -device NRF52832_XXAA -if SWD -speed 4000 -autoconnect 1 -CommandFile /dev/stdin << 'EOF'
halt
erase
loadbin nrf52832-flash.bin, 0x00000000
loadbin nrf52832-uicr.bin, 0x10001000
r
g
exit
EOF

# Or via nrfjprog
nrfjprog -f nrf52 --chiperase --program nrf52832-flash.hex --verify
nrfjprog -f nrf52 --program nrf52832-uicr.hex --verify --reset
```
