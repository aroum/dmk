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
| **External I²C EEPROM**   | I²C `0x54`, offsets `0x0000–0x7FFF` on JIS A4 | Stock persistent data, including the keymap |

- The stock update container holds six payloads: `MAIN` (STM32), `BT` (Nordic nRF52 radio), and `TP1`–`TP4` (gesture controllers). DMK targets `MAIN` only.
- The A2 dossier records a successful PFU HID update to a custom prober and return to stock `B0.09` via the prober's bootloader handoff. Local backups include the PFU loader and a 226,616-byte flash dump (covering less than the full 262,144-byte flash address space); stock restore after an application that fails before handoff remains unverified.

### JIS and ANSI EEPROM Differences

The available external EEPROM dump is from a JIS **PD-ID120B rev A4**. U5 is on I²C1 (`PB9` SDA, `PB8` SCL) at 7-bit address `0x54` and takes a two-byte memory address. Two independent reads matched and the address wrapped at `0x8000`, confirming 32 KiB. The stock firmware version at the time of the dump is unknown. No ANSI EEPROM dump was available for comparison.

| EEPROM byte offsets (inclusive) | JIS A4 dump | ANSI PD-ID100 evidence |
| --- | --- | --- |
| `0x0000–0x0035` | Data before the keymap. Field meanings and integrity checks are unverified. | Offsets and contents unverified. |
| `0x0036–0x0125` | Base keymap, 120 big-endian 16-bit entries. 115 entries match the B2.09 default at the same coordinates. | B0.09 has a distinct Base keymap in `MAIN`. Placement in EEPROM is unverified. |
| `0x0126–0x0215` | Fn1 keymap, identified by comparison with B2.09 defaults. | EEPROM offset unverified. |
| `0x0216–0x0305` | Fn2 keymap, identified by comparison with B2.09 defaults. | EEPROM offset unverified. |
| `0x0306–0x03F5` | Fn3 keymap, identified by comparison with B2.09 defaults. | EEPROM offset unverified. |
| `0x03F6–0x7FFF` | Unmapped. Preserve these bytes as part of a full backup. | Unmapped. |

Each JIS layer has an 8 × 15 logical matrix in row-major order. The offset of a key is `0x0036 + layer * 0xF0 + 2 * (row * 15 + column)`, with zero-based layer, row, and column. The stock defaults embedded in `MAIN` use little-endian entries and start at STM32 flash address `0x0801DC74` for JIS B2.09 and `0x0801DB70` for ANSI B0.09. These images provide the logical matrix geometry and default assignments. The ANSI image alone does not establish the external EEPROM record layout.

### External EEPROM Backup and Writes

- The JIS backup used the patched prober's `AT+EEREAD` to save all 32 KiB. The external EEPROM is separate from the STM32 flash, so keep its backup alongside the flash backup. It may contain board-specific data or Bluetooth pairing material. Keep the raw dump private.
- For stock keymap changes, use the PFU Keymap Tool. Direct writes and full EEPROM restoration have not been verified. The page-write behavior, metadata, and integrity fields need confirmation from before-and-after dumps before documenting a raw write procedure. Keep JIS and ANSI backups tied to the original board.
- DMK persists its VIA/Vial keymap and settings in internal STM32 flash starting at `0x0802F000`. Its settings writer does not write to U5. Flashing a stock `MAIN` image does not restore an external EEPROM backup.

## Backup

### DFU

ST system-memory DFU enumerates as `0483:DF11`. On A2, a short `SW1` press under the space bar resets the MCU, and a hold of ~5 seconds enters ROM DFU (blocked if RDP level 1 is active).

### SWD / J-Link

Note that driving `PA14` for RGB LED rail gate makes `SWCLK` (`PA14`) unavailable while running, matching stock firmware.

## Restore

### Flasher tools

The desktop app (`studio_flasher_gui.py`) and the WebHID page (`studio-flasher.html`) wrap the same PFU HID transfer as `firmup.py`; see [Install](install.md). The PFU bootloader enumerates as `04FE:0015` on the A2 revision and `04FE:0016` on earlier revisions (usage page `0xFF00`, usage `0x0001`); all flashers support both.

> [!NOTE]
> `firmup.py enter` uses the boot HID interface, which Paranoid Mode (DIP 1 `ON`) disables. With DIP 1 `ON`, use `Esc` or DIP 6 at startup instead.

To return to stock firmware from running DMK:

1. Enter the bootloader. From stock, `firmup.py enter` sends vendor HID command `0x0B` (`0xFF60`/`0x0061`) to call `platform_bootloader_jump()`. From DMK, `Esc` held at startup or DIP 6 is more reliable than the warm `0B 02` handoff.
2. Flash the standalone stock `MAIN` image using the desktop app, the WebHID page, or `firmup.py flash <stock.main.bin>`.

### `Esc` / DIP 6 at Startup / Fault Recovery

DMK requests the PFU updater when `Esc` is held at startup, when `SW2` DIP 6 is `ON` at startup, after a HardFault, or after a watchdog reset caused by this firmware (Esc/DIP paths validated on hardware; HardFault/watchdog paths pending).

### Recovery model

- **Soft brick** (DMK runs but is unbootable or unwanted): `Esc` held at boot, a `firmup.py enter` `0x0B` handoff, or a HardFault/watchdog reset requests the PFU bootloader, then reflash a known-good `MAIN`.
- **Hard brick** (crash before the reset handler runs): hold `SW1` under the space bar for ~5 seconds to enter ROM DFU (`0483:DF11`), regress RDP 1→0 (mass-erase, which also erases the PFU loader), then restore a full-flash snapshot before reflashing.

### Capturing a validated backup (prober)

A full-flash snapshot is the only recoverable-from-hard-brick path and must be captured while the PFU bootloader is intact:

1. `firmup.py enter` to reach the PFU bootloader.
2. `firmup.py flash prober.main.bin` (a `hhkb-studio-re` prober image).
3. `studio_probe.py dump --out pfu-bootloader.bin` (at `0x8400`).
4. `studio_probe.py dump --len 0x40000 --out pfu-full-flash.bin`.
5. `studio_probe.py boot` (`AT+BOOT`) to return to the application.
6. `firmup.py flash stock.main.bin` to restore stock.

Keep both dumps plus a standalone stock `MAIN` image; verify their SHA-256 hashes and test the round-trip before relying on it.
