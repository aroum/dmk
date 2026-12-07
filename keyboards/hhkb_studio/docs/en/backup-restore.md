**Language:** [English](backup-restore.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Backup & restore

> [!WARNING]
> Back up Flash and EEPROM before doing anything else. The A2 unit reported RDP level 1 (`OPTR` low byte `0xBB`), which blocks ROM DFU and SWD access to protected flash, and RDP regression mass-erases flash including the PFU loader.

## Memory

### Memory Map

Ranges are start-inclusive and end-exclusive (STM32L433RCT6, 256 KiB Flash, 64 KiB SRAM):

| Region                    | Address Range               | Purpose                                                                                                     |
| :------------------------ | :-------------------------- | :---------------------------------------------------------------------------------------------------------- |
| **PFU Bootloader**        | `0x08000000–0x08008400`     | PFU bootloader code and 16-byte application record at `0x08008000` (keep outside DMK image)                 |
| **DMK / Stock `MAIN`**    | `0x08008400–0x0802F000`     | Application vector table and firmware (`B0.09` stock `MAIN` payload is 92,750 bytes including trailer)      |
| **Settings (provisional)**| `0x0802F000` / `0x0802F108` | Stock settings references (treat `0x0802F000` as provisional upper bound for DMK)                           |
| **External I²C EEPROM**   | I²C `0x54`                  | External EEPROM accessed by stock firmware                                                                  |

- The stock update container holds six payloads: `MAIN` (STM32), `BT` (Nordic nRF52 radio), and `TP1`–`TP4` (gesture controllers). DMK targets `MAIN` only.
- The A2 dossier records a successful PFU HID update to a custom prober and return to stock `B0.09` via the prober's bootloader handoff. Local backups include the PFU loader and a 226,616-byte flash dump (covering less than the full 262,144-byte flash address space); stock restore after an application that fails before handoff remains unverified.

## Backup

### DFU

ST system-memory DFU enumerates as `0483:DF11`. On A2, a short `SW1` press under the space bar resets the MCU, and a hold of ~5 seconds enters ROM DFU (blocked if RDP level 1 is active).

### SWD / J-Link

Note that driving `PA14` for RGB LED rail gate makes `SWCLK` (`PA14`) unavailable while running, matching stock firmware.

## Restore

### `firmup.py` / PFU Updater

To return to stock firmware from running DMK:

1. Run `python3 keyboards/hhkb_studio/tools/firmup.py enter` — this sends vendor HID command `0x0B` (`0xFF60`/`0x0061`), calling `platform_bootloader_jump()` to reboot into the PFU bootloader (`04FE:0015`).
2. Flash the standalone stock `MAIN` image using `python3 keyboards/hhkb_studio/tools/firmup.py flash <stock.main.bin>` or the official PFU updater.

### `Esc` at Startup / Fault Recovery

DMK requests the PFU updater when `Esc` is held at startup, after a HardFault, or after a watchdog reset caused by this firmware (paths pending hardware validation).

### DFU

### SWD / J-Link
