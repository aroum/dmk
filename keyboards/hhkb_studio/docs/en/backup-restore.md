**Language:** [English](backup-restore.md) | [Русский](../ru/backup-restore.md)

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

### ANSI and JIS EEPROM Map

| Field | ANSI PD-ID100 | JIS PD-ID120B A4 |
| --- | --- | --- |
| EEPROM interface | I²C `0x54` on I²C1 (`PB9` SDA, `PB8` SCL), two-byte memory address | U5 on I²C1 (`PB9` SDA, `PB8` SCL), 7-bit address `0x54`, two-byte memory address |
| EEPROM capacity | **32 KiB (24C256)** | 32 KiB (`0x0000–0x7FFF`) |
| Stock default keymap in STM32 flash | `0x0801DB70` (B0.09) | `0x0801DC74` (B2.09) |
| EEPROM Base keymap | `0x0036–0x00E9` | `0x0036–0x0125` |
| EEPROM Fn1 keymap | `0x00EA–0x019D` | `0x0126–0x0215` |
| EEPROM Fn2 keymap | `0x019E–0x0251` | `0x0216–0x0305` |
| EEPROM Fn3 keymap | `0x0252–0x0305` | `0x0306–0x03F5` |
| Other EEPROM fields | header `0x0000–0x0035`; backup copies at `0x0f00`/`0x1e00`/`0x2d00`; board identity `0x7f58–0x7fc6` | `0x0000–0x0035` and `0x03F6–0x7FFF` are unmapped |

EEPROM offsets above include both endpoints. Each layer is 16-bit big-endian in row-major order: ANSI 6 × 15 = 90 entries (Base at `0x0036`, 0xB4 bytes per layer), JIS 8 × 15 = 120 entries (Base at `0x0036`, 0xF0 bytes per layer). The byte offset of a key is `0x0036 + layer * stride + 2 * (row * 15 + column)` with `stride` = 0xB4 (ANSI) or 0xF0 (JIS), zero-based indices. The defaults in STM32 flash use little-endian entries.

### EEPROM and DMK Settings Writes

Use the PFU Keymap Tool to change stock assignments. Direct EEPROM writes and full EEPROM restoration are unverified. Keep EEPROM backups tied to the original board.

DMK saves VIA/Vial settings to internal STM32 flash starting at `0x0802F000`. The external I²C EEPROM is outside that write path. Both stock MAIN images reference `0x0802F000` and `0x0802F108` in internal flash; that flash region is blank on stock, and the stock's settings live in the external EEPROM `0x54`. DMK's settings save erases only the `0x0802F000` pages, and the `0x54` EEPROM is byte-identical before the save, after the save, and after reflashing stock (verified on ANSI, sha256 `ba963142…`).

## Backup

### DFU

ST system-memory DFU enumerates as `0483:DF11`. On A2, a short press of the service button (`SW1`) under the space bar resets the MCU, and a hold of ~5 seconds enters ROM DFU (blocked if RDP level 1 is active).

### SWD / J-Link

Note that driving `PA14` for RGB LED rail gate makes `SWCLK` (`PA14`) unavailable while running, matching stock firmware.

## Restore

### Flasher tools

The desktop app (`hhkb_studio_flasher_desktop.py`) and the WebHID page (`hhkb_studio_flasher.html`) wrap the same PFU HID transfer as `firmup.py`; see [Install](install.md). The PFU bootloader enumerates as `04FE:0015` on the A2 revision and `04FE:0016` on earlier revisions (usage page `0xFF00`, usage `0x0001`); all flashers support both.

> [!NOTE]
> `firmup.py enter` uses the boot HID interface, which [Paranoid Mode](install.md#paranoid-mode) (DIP 1 `ON`) disables. With DIP 1 `ON`, use `Esc` or [DIP 6](#esc--dip-6-at-startup--fault-recovery) at startup instead.

To return to stock firmware from running DMK:

1. Enter the bootloader. From stock, `firmup.py enter` sends vendor HID command `0x0B` (`0xFF60`/`0x0061`) to call `platform_bootloader_jump()`. From DMK, `Esc` held at startup or DIP 6 is more reliable than the warm `0B 02` handoff.
2. Flash the standalone stock `MAIN` image using the desktop app, the WebHID page, or `firmup.py flash <stock.main.bin>`.

### `Esc` / DIP 6 at Startup / Fault Recovery

DMK requests the PFU updater when `Esc` is held at startup, when DIP 6 is `ON` at startup, after a HardFault, or after a watchdog reset caused by this firmware (Esc/DIP paths validated on hardware; HardFault/watchdog paths pending).

### Recovery model

- **Soft brick** (DMK runs but is unbootable or unwanted): `Esc` held at boot, a `firmup.py enter` `0x0B` handoff, or a HardFault/watchdog reset requests the PFU bootloader, then reflash a known-good `MAIN`.
- **Hard brick** (crash before the reset handler runs): hold the service button (`SW1`) under the space bar for ~5 seconds to enter ROM DFU (`0483:DF11`), regress RDP 1→0 (mass-erase, which also erases the PFU loader), then restore a full-flash snapshot before reflashing.

### Capturing a validated backup (prober)

A full-flash snapshot is the only recoverable-from-hard-brick path and must be captured while the PFU bootloader is intact:

1. `firmup.py enter` to reach the PFU bootloader.
2. `firmup.py flash prober.main.bin` (a `hhkb-studio-re` prober image).
3. `studio_probe.py dump --out pfu-bootloader.bin` (at `0x8400`).
4. `studio_probe.py dump --len 0x40000 --out pfu-full-flash.bin`.
5. `studio_probe.py boot` (`AT+BOOT`) to return to the application.
6. `firmup.py flash stock.main.bin` to restore stock.

Keep both dumps plus a standalone stock `MAIN` image; verify their SHA-256 hashes and test the round-trip before relying on it.
