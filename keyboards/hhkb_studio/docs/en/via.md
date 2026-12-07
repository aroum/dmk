**Language:** [English](via.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Configuring in VIA/DIA and Vial

## Vial

Vial uses [vial.json](../../vial.json) for runtime keymap editing.

## VIA/DIA

### Loading `via.json`

Load [via.json](../../via.json) in VIA or DIA. ANSI enumerates as `CAFE:4015` and JIS as `CAFE:4016`.

### Bluetooth Keycodes

Use the remappable custom keycodes in VIA/Vial/DIA (`0x7E02`–`0x7E10`). Former hardcoded `Fn+Q` and `Fn+Control+number` shortcuts are not installed.

| Keycode          | Code            | Action                                                                                   |
| ---------------- | --------------- | ---------------------------------------------------------------------------------------- |
| **BLE 1–4**      | `0x7E02`–`0x7E05`| Select existing bond 1–4 (empty slot ignored)                                            |
| **Pair 1–4**     | `0x7E06`–`0x7E09`| Start pairing in slot 1–4 (may replace existing bond)                                    |
| **Show Battery** | `0x7E0A`        | Indicate battery status on RGB LEDs (`PA4–PA10`, `PA14`)                                 |
| **Pair Last**    | `0x7E0D`        | Pair remembered profile                                                                  |
| **Show Profile** | `0x7E0E`        | Indicate active profile on RGB LEDs (`PA4–PA10`, `PA14`)                                 |
| **Next Profile** | `0x7E0F`        | Advance to next Bluetooth profile (`4` wraps to `1`)                                     |
| **BT / USB**     | `0x7E10`        | Switch between remembered Bluetooth profile and USB                                      |

Power off and sleep keycodes are reserved but not implemented because their nRF52 command bytes are not known.

### Pointing Stick and Gesture Pads

`via.json` exposes a **Pointer → Pointing Stick** menu:

- **Cursor speed (0-255, 100 = 1x)** (`id_studio_pointer_speed`): adjusts pointing stick sensitivity (`100` = 1× default).
- **Reset keymap & pointer to defaults** (`id_studio_reset`): resets the keymap and pointer speed to defaults.

Physical mouse buttons send left, middle, and right clicks; the pointing-stick press and each gesture-pad direction (4 pads × 2 directions = 8 virtual keys in rows 4–5 of `via.json` / `vial.json`) are injected as synthetic matrix keys and can be remapped to any keycode in VIA, DIA, or Vial. By default, the side gesture pads scroll vertically and the front pads scroll horizontally.

### Debug
