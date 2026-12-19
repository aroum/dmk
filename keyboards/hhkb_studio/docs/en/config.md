**Language:** [English](config.md) | [Русский](../ru/config.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Configuration

## Build Defines

### Model and Layout

| Flag         | Purpose                                                                          |
| ------------ | -------------------------------------------------------------------------------- |
| *(default)*  | HHKB Studio ANSI (`PD-ID100B`, USB ID `CAFE:4015`)                               |
| `STUDIO_JIS` | Provisional HHKB Studio JIS (`PD-ID120`, USB ID `CAFE:4015`)                     |

## Matrix Wake

DMK uses its IRQ scanner on both layouts. With no debounced key held and no transition awaiting debounce, the scanner asserts the rows and waits for a column to go low. Eleven columns use EXTI. `TIM6` samples the GPIO levels every 1 ms while waiting, covering `PC0–PC3` because those EXTI lines belong to the gesture pads on port B. Once awake, the scanner uses the 1 ms debounce cadence on both USB and Bluetooth. Check wake and key timing for both groups on hardware.

## Bluetooth and Battery Operation

Studio follows the Hybrid output policy, using the Studio's stock UART radio protocol:

- **Output routing:** on USB power, USB is the default output. Selecting or pairing a BLE profile explicitly selects Bluetooth even with a USB host connected. Link loss keeps that output selected (keys do not fall back to USB while Bluetooth reconnects). On battery, Bluetooth is always the output.
- **Host switching:** `BT/USB` returns to the remembered profile; on battery it keeps Bluetooth active and selects USB for the next cable connection. Unplugging USB requests the last profile; plugging it in selects USB unless Bluetooth was explicitly selected while USB-powered. Accepted profile selections are saved through the Vial storage task (spare settings index 24); allow its deferred save to finish before removing power. Default before any saved selection is profile 1. This does not reset the keymap, change pointing-stick speed, or erase radio bonds.
- **State cleanup & passkeys:** the previous output receives released keyboard, consumer, and mouse-button states when changing hosts. The new link receives current held state; old pointer movement is never replayed. Reconnection retries target the remembered bond, leave active pairing alone, and never auto-pair. Passkey digits use the stock radio command FIFO (including Backspace/Delete and keypad digits).
- **VBUS and battery sensing:** with no VBUS on `PC5`, DMK powers down the USB peripheral and `HSI48` until the cable returns. On batteries, it enables the divider while sampling `PA0`, then releases it. Battery voltage is sent to the radio in centivolts (scale traced in stock code; needs comparison against a meter). Deep stop/standby, wake sources, and battery current remain to be validated before enabling deep sleep.

## Flash and RAM Usage

## EEPROM Storage

DMK stores its unified Vial buffer (keymap + settings) in the **internal STM32 flash** at `0x0802F000` (pages 94+, 2 KiB each on the L433), above the app image region `0x08008400..0x0802F000`. Saving settings erases and reprograms only those pages.

The **stock firmware** keeps its user settings in the **external I²C EEPROM at 7-bit `0x54`** (`PB8`/`PB9` on `I2C1`, `PB7` write-protect). DMK has no code path that reads or writes that EEPROM. This boundary is hardware-verified on an ANSI `PD-ID100B`: after saving a VIA/Vial setting in DMK, the internal page at `0x0802F000` holds DMK's Vial buffer (magic `0x44aad049`), while a 32 KiB dump of `0x54` is byte-identical before the save, after the save, and after reflashing stock (sha256 `ba963142…`). Both stock `MAIN` images reference the internal flash literals `0x0802F000` and `0x0802F108`, but that region is blank on stock — DMK owns those pages for its Vial buffer, and the stock's settings live in the EEPROM `0x54`.

### Stock EEPROM (ANSI `PD-ID100B`, read-only dump)

The stock EEPROM at `0x54` is a **24C256 (32 KiB, two-byte word addressing)** — the same part as the JIS unit. It was mapped with two-byte reads (`AT+WRRD16`); the single-byte `AT+WRRD`/`AT+READ` give a shifted/stuck view and must not be used.

| Offset | Content |
| --- | --- |
| `0x0000–0x0035` | header: `e9 fe` magic, flag `ff` at `0x07`, layout bytes `25 12 05` at `0x23` |
| `0x0036–0x00e9` | Base layer keymap (90 × 16-bit BE, row-major) |
| `0x00ea–0x019d` | Fn1 layer keymap |
| `0x019e–0x0251` | Fn2 layer keymap |
| `0x0252–0x0305` | Fn3 layer keymap |
| `0x0306–0x0eff` | unused (zero) |
| `0x0f00 / 0x1e00 / 0x2d00` | three backup copies of header-tail + keymap (0xf00-byte spacing) |
| `0x3000–0x7f57` | unused (zero) |
| `0x7f58–0x7fc6` | board identity + settings: `PD-ID100B`, firmware `B009`, HW rev `A3`, serial `CRWT001365` |
| `0x7fc7–0x7fff` | `ff` fill |

Each keymap layer is 6 rows × 15 columns = 90 entries in row-major order, 16-bit big-endian. `0x0000` = no key, `0x0001` = transparent (fall through), `0x51xx` = Fn/layer keys, `0x5fxx` = media/consumer, `0x00xx` = HID keycode.

### Hardware verification (ANSI `PD-ID100B`)

The map and boundary are captured by booting the prober (the same image the flasher's Backup tab uses) and driving the stock EEPROM over its I²C pass-through. Enter the bootloader first (Esc held at boot, or DIP 6), then:

1. Flash a prober image with two-byte `AT+WRRD16` support (e.g. `firmup.py flash prober-wrrd16.main.bin` — the repo's `prober.main.bin` is single-byte only).
2. Dump the EEPROM at `0x54` in ≤32-byte two-byte reads: `AT+I2CLEASE=2000` then `AT+WRRD16=PB9,PB8,0x54,<hi>,<lo>,<len>`.
3. Confirm capacity by probing the power-of-2 boundaries `0x100`, `0x1000`, …, `0x8000`: `0x8000` returns the same bytes as `0x0000` (wrap) → 32 KiB (24C256).
4. Dump the internal flash page: `AT+DUMP=0802F000,1000` — blank on stock, non-blank (Vial buffer, magic `0x44aad049`) after a DMK save.
5. Restore DMK: `AT+BOOT` then `firmup.py flash <dmk main image>`.

**Round-trip check:** save a VIA/Vial setting in DMK (wait ~2 s for the deferred Vial write), re-dump the EEPROM, then reflash stock and re-dump again. Both dumps must be byte-identical to the baseline taken before the DMK save — that proves DMK never writes `0x54`, and returning to stock reads the same unchanged settings.

### Boot-time recovery

- **Esc held at boot** or [**DIP 6** on at boot](backup-restore.md#esc--dip-6-at-startup--fault-recovery) enters the PFU bootloader and preserves settings.
- **DIP 5 + DIP 6 on at boot** erases only the DMK-owned flash pages at `0x0802F000` and then enters the PFU bootloader. The stock external EEPROM (`0x54`) is left untouched.
