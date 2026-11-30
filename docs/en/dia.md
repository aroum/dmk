# DIA

**DIA** (`tools/dia.html`) is a standalone, zero-dependency WebHID configurator for all DMK-powered keyboards (digital/mechanical and analog).

## Design Goals

- **Standard protocols only:** Uses the existing VIA v3 Raw HID interface (`UsagePage 0xFF60`, `Usage 0x61`) and DMK Debug Console (`UsagePage 0xFF31`, `Usage 0x74`). No proprietary firmware protocol is required.
- **Zero MCU overhead:** Adds **0 bytes** of Flash/RAM to firmware. Existing `via.json` definitions remain 100% compatible with `usevia.app`.
- **Capability-driven UI:** Automatically adapts tabs and controls based on hardware tags (`digital` / `analog`).
- **Single-file portability:** Pure HTML/CSS/JS with no external libraries or build step; runs locally via `localhost` or statically on GitHub Pages.

---

## Current Capabilities (`tools/dia.html`)

### 1. Connection & Modes

- **WebHID (`VID 0xCAFE`):** Connects to VIA (`0xFF60`) and optionally attaches the HID Debug Console (`0xFF31`).
- **Load `via.json`:** Loads any VIA v3 definition file locally.
- **Offline Demo Presets:** Built-in `Analog` and `Digital` presets allow testing tag-based UI filtering, keymap rendering, and animations without hardware attached.

### 2. Keymap

- Reads/writes keycodes via VIA (`0x11` layer count, `0x04` get keycode, `0x05` set keycode).
- Supports switching active layers and `layouts.labels` options (e.g., **ANSI / JIS** on HHKB).
- Quick keycode palette (`TRNS`, `MO`, `DF`, `TO`, `customKeycodes`) and manual keycode/hex input (`KC_A`, `DF(2)`, `0x5242`).

### 3. Settings & Lighting

- Renders custom `menus` from `via.json` and built-in VIA menus (`qmk_backlight`, `qmk_rgblight`, `qmk_rgb_matrix`).
- Evaluates `showIf` expressions dynamically.
- Applies `__dmk_meta` scaling and units (e.g., displaying raw `5..50` as `50..500 ms` numeric inputs).
- Persists changes to EEPROM/Flash via `VIA_CUSTOM_SAVE` (`0x09`).

### 4. Macros

- Reads and writes the VIA macro buffer (`0x0C`–`0x0F`).

### 5. Live Travel

- Renders the physical key layout from `layouts.keymap`.
- Parses `[ANALOG] R<r> C<c> : raw=<n> base=<n> peak=<n> travel=<pct>%` lines from `0xFF31`.
- Animates per-key actuation depth (`0–100%`) in real time and displays `raw / base / peak` on hover.
- Includes an offline **Simulate Travel** button for UI testing.

### 6. Calibration

- Uses the start and finish controls declared in the VIA definition.
- Parses `[CAL]` progress and `[CAL] missing:` reports from `0xFF31`, highlighting calibrated keys in green and missing keys in amber.
- Includes an offline **Simulate Calibration** button.

### 7. Console (`0xFF31`)

- Live HID debug console log viewer.

---

## Firmware support for the analog tester

- Expose VIA Raw HID (`0xFF60:0x61`) and the HID console (`0xFF31:0x74`). Set `@board|sensing=analog` in `__dmk_meta`. Use the same matrix coordinates in `layouts.keymap` and console reports.
- Expose a VIA stream toggle with binding name `id_hhkb_debug_enable` or `id_hhkb_debug_ec`. When enabled, emit newline-terminated `[ANALOG] R<row> C<col> : raw=<adc> base=<baseline> peak=<peak> travel=<percent>% <DN|UP>` lines. `DN` and `UP` report logical actuation state. An `UP` sample can still have nonzero travel.
- Send one `travel=0% UP` as each tracked key returns to rest. Keep pending rest reports per key until the console can send them. Cancel a key's pending rest report when a newer active sample supersedes it. A rest report may use the calibrated baseline as its `raw` value.
- Expose VIA buttons with bindings `id_hhkb_cal_start` and `id_hhkb_cal_finish`. DIA uses the channel, ID and button value from the definition. The firmware collects baseline and peak data, applies and saves calibration on Finish, and sends progress through the HID console. Include `[CAL]`, `R<row> C<col>` and `peak=<value>` (or `peak: <value>`) on each key's progress line. Optional `[CAL] missing:` or `[CAL] unchanged:` lines can list coordinates.

## `__dmk_meta` Specification

`usevia.app` validates `via.json` using a strict JSON Schema (`additionalProperties: false`), which rejects custom keys at the root or inside menu controls.

To embed DIA metadata inside `via.json` without breaking VIA validation or showing extra UI in `usevia.app`:

- Place a single `dropdown` control named `"__dmk_meta"` inside an existing submenu.
- Set `"showIf": "{<existing_control_id>} == 99"` (or another impossible value) so `usevia.app` hides it completely.
- Firmware build scripts (such as `tools/hhkb/generate_vial.py`) can strip `"__dmk_meta"` controls before compressing `vial.json` into firmware.

If `"__dmk_meta"` is omitted, DIA defaults to:

```text
@board|sensing=digital
```

### Record Format

Each entry in `options` is a pipe-delimited string (`<kind>|key=value|...`):

```json
{
  "label": "__dmk_meta",
  "type": "dropdown",
  "options": [
    ["@board|sensing=analog", 0],
    ["@ctrl|id=id_hhkb_tapping_term|unit=ms|scale=10|step=10|ui=number", 1],
    [
      "@ctrl|id=id_hhkb_actuation|unit=mm|scale=0.1|step=0.1|ui=slider_num|req=analog",
      2
    ],
    [
      "@ctrl|id=id_hhkb_rt_press|unit=mm|scale=0.05|step=0.05|ui=slider_num|req=analog",
      3
    ],
    ["@tab|id=cal|req=analog", 4]
  ],
  "content": ["id_hhkb_tapping_term", 0, 14],
  "showIf": "{id_hhkb_tapping_term} == 99"
}
```

#### 1. `@board` — Board Capabilities

| Key       | Values                                                  | Description                                                                                                                                                        |
| :-------- | :------------------------------------------------------ | :----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `sensing` | `digital`, `analog`                                     | Switch sensing type (`digital` hides analog tabs/controls).                                                                                                        |
| `caps`    | Optional comma-separated extension tags, such as `midi` | Calibration and travel are available by default for analog boards. Scan diagnostics require no tag. Rapid Trigger and Bluetooth controls come from the definition. |

#### 2. `@ctrl` — Control Presentation & Gating

| Key     | Values                            | Description                                                                           |
| :------ | :-------------------------------- | :------------------------------------------------------------------------------------ |
| `id`    | String (`id_...`)                 | Target control ID from `menus`.                                                       |
| `unit`  | e.g. `ms`, `mm`, `Hz`             | Display unit label.                                                                   |
| `scale` | Number (e.g. `10`, `0.1`, `0.05`) | Multiplier from raw VIA integer to human-readable unit.                               |
| `step`  | Number                            | Input step in scaled units.                                                           |
| `ui`    | `number`, `slider_num`            | Overrides default VIA slider with a numeric input or combined slider + numeric input. |
| `req`   | Comma-separated tags              | Control is shown only if the board satisfies all listed tags.                         |

#### 3. `@tab` — Tab Gating

| Key   | Values                                 | Description                                               |
| :---- | :------------------------------------- | :-------------------------------------------------------- |
| `id`  | Tab identifier (`travel`, `cal`, etc.) | Target DIA tab.                                           |
| `req` | Comma-separated tags                   | Tab is shown only if the board satisfies all listed tags. |
