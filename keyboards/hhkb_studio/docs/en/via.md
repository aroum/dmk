**Language:** [English](via.md) | [Русский](../ru/via.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Configuring in VIA/DIA and Vial

## Vial

Vial reads the shared Studio definition from the connected keyboard.

## VIA/DIA

### Loading `via.json`

Load the shared [via.json](../../via.json) in [VIA](https://usevia.app) for either layout. DIA can also read this definition from the keyboard. Both builds use USB ID `CAFE:4015` and report their fixed layout over VIA. On the provisional JIS layout, the four bottom gesture inputs share matrix coordinates with physical keys.

### DIA properties

The shared `via.json` declares Studio as a digital keyboard with mouse support through `__dmk_meta`. DIA displays Hold-Tap, Quick Tap and SOCD delay in milliseconds and the sleep timeout in minutes. The metadata block is hidden in VIA. See the [DIA metadata specification](../../../../docs/en/dia.md#__dmk_meta-specification).

### Bluetooth Keycodes

Use the remappable custom keycodes in VIA/Vial/DIA (`0x7E02`–`0x7E10`). Former hardcoded `Fn+Q` and `Fn+Control+number` shortcuts are not installed.

| Keycode          | Code              | Action                                                   |
| ---------------- | ----------------- | -------------------------------------------------------- |
| **BLE 1–4**      | `0x7E02`–`0x7E05` | Select existing bond 1–4 (empty slot ignored)            |
| **Pair 1–4**     | `0x7E06`–`0x7E09` | Start pairing in slot 1–4 (may replace existing bond)    |
| **Show Battery** | `0x7E0A`          | Indicate battery status on RGB LEDs (`PA4–PA10`, `PA14`) |
| **Pair Last**    | `0x7E0D`          | Pair remembered profile                                  |
| **Show Profile** | `0x7E0E`          | Indicate active profile on RGB LEDs (`PA4–PA10`, `PA14`) |
| **Next Profile** | `0x7E0F`          | Advance to next Bluetooth profile (`4` wraps to `1`)     |
| **BT / USB**     | `0x7E10`          | Switch between remembered Bluetooth profile and USB      |

Power off and sleep keycodes are reserved but not implemented because their nRF52 command bytes are not known.

### Settings

`via.json` exposes a **Studio** menu, editable in both usevia.app and DIA:

- **Hold-Tap** provides Tapping Term, Permissive Hold, Tap Preferred and Quick Tap. Tapping Term defaults to 200 ms. Tapping Term, Permissive Hold and Quick Tap share the values in Vial **QMK Settings**.
- **Grave Escape** controls the behavior of `KC_GESC`. Assign `KC_GESC` (`0x7C16`) in the keymap to use Grave Escape. Its settings choose the modifier to suppress in reports and which held modifiers force Escape.
- **LED** configures a mode and color for each RGB LED. Use **Off**, **Debug heartbeat**, **Caps Lock**, **Non-base layers**, or **Default layer 2**. **Automatic** keeps the previous default mode. Pairing, passcode entry, profile and battery indications keep their existing colors, timing and priority.
- **Bluetooth** selects a profile or starts pairing on a specific slot. Pairing can replace an existing bond. The status shows the connected BLE profile, USB output, or BLE disconnected.
- **SOCD** resolves simultaneous W/S and A/D presses. It is off by default. Choose Last Input Priority, Absolute Priority, or Neutral, with an optional switch delay of up to 31 ms.
- **Debug** shows the firmware version and actual scans per second. The interrupt-driven matrix can report zero while idle.

Pointer, gesture and power controls:

- **Cursor speed (0-2000, 1000 = 1x)** (`id_studio_pointer_speed`): pointing stick sensitivity (`1000` = 1× default, `2000` = 2×).
- **X-scroll speed / Y-scroll speed (0-2000, 1000 = 1x)** (`id_studio_scroll_x_speed`, `id_studio_scroll_y_speed`): trackpoint scroll sensitivity per axis.
- **Pointing Stick horizontal/vertical deadzone (0-200, 0 = off)** (`id_studio_stick_h_deadzone`, `id_studio_stick_v_deadzone`): minimum stick deflection before cursor motion.
- **Gesture Pad deadzones (0-50, 0 = off)** (`id_studio_slider_left_deadzone`, `id_studio_slider_right_deadzone`, `id_studio_slider_bottom_left_deadzone`, `id_studio_slider_bottom_right_deadzone`): minimum slide before a pad scroll registers.
- **Power saving** (`id_studio_power_saving`), **Sleep after inactivity (minutes, 0 = off)** (`id_studio_sleep_minutes`), **Wake on key press** (`id_studio_matrix_wake`).
- **Reset now** (`id_studio_reset`): resets the keymap and pointer settings to defaults.

**TrackPoint scroll:** while the center mouse button is held, the pointing stick scrolls instead of moving the cursor — vertical stick motion is the vertical wheel, horizontal motion is horizontal pan, and diagonal motion scrolls both axes together. The center-button press is cancelled during scroll (no middle click is sent to the host); a tap without stick motion still emits a middle click. A short pause is inserted when the scroll direction changes so the host's scroll-gesture recognition releases its axis lock.

Physical mouse buttons otherwise send left and right clicks; the pointing-stick press and each gesture-pad direction (4 pads × 2 directions = 8 virtual keys in rows 4–5 of `via.json` / `vial.json`) are injected as synthetic matrix keys and can be remapped to any keycode in VIA, DIA, or Vial. By default, the side gesture pads scroll vertically and the front pads scroll horizontally.

### English typing assistance

See [Language Model](language-model.md) for the two **Studio → Language Model** switches, supported input, and examples.

### Debug

Use VIA **Key Tester** to check inputs over USB. See [Debug & Diagnostics](debug.md) for radio and sleep diagnostics and [Troubleshooting](install.md#troubleshooting) for connection and bootloader issues.

## Key Overrides

Official Studio builds include Key Overrides. Import `hhkb-studio-via.json` from the release in VIA or DIA and open **Studio → Key Overrides**. Local builds require `HHKB_KEY_OVERRIDES` and the extended definition. [Build instructions](build.md#key-overrides)

The first enabled rule that matches the active layer, input key, and exact modifier combination wins. For example, map Ctrl+H to Backspace on layer 0 while keeping Ctrl+H on layer 2. All 16 rules start disabled.
