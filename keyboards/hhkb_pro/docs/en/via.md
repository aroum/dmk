**Language:** [English](via.md) | [Русский](../ru/via.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Configuring in VIA/DIA and Vial

## Vial

Vial uses `vial.json` and supports live keymap editing. Custom controls are not exposed in Vial, so you cannot configure actuation point, calibration, scan rate, LEDs, or Rapid Trigger there. Use [VIA](https://www.usevia.app/) / [DIA](https://aroum.github.io/dmk/dia/) for those settings.

## VIA/DIA

### Loading `via.json`

For official builds, import the release’s `via.json` to access **HHKB Settings → Key Overrides**. For local builds with `HHKB_KEY_OVERRIDES`, import the generated `via-overrides.json`. Local builds without the flag use the base definition linked below. [Build instructions](build.md#key-overrides)

#### DIA

1. Open [DIA](https://aroum.github.io/dmk/dia/) and go to **Design → Load JSON**.
2. Select the HHKB [via.json](../../via.json) file.
3. Connect the keyboard via **Connect keyboard**. Open **Console** to view diagnostic output.

#### VIA

1. Open [VIA](https://www.usevia.app/).
2. Go to **Settings** and enable **Show Design tab**.
3. Open the **Design** tab, click **Load Draft Definition**, and select [via.json](../../via.json) from the keyboard directory or release files.
4. Connect the keyboard and open **HHKB Settings**.

All variants enumerate as **HHKB Professional** (`cafe:4014`). Firmware reports the physical layout to VIA/DIA and Vial. When updating from an older build, load the unified `via.json` and re-authorize the device.

> [!TIP]
> **If layer 0 shows blank keycaps without legends:**
> Switch to **Layer 1** and back to **Layer 0** (`Layer 1 → Layer 0`) — legends render immediately from cache.

### DIA properties

The shared `via.json` declares HHKB Professional as an analog keyboard with mouse support through `__dmk_meta`. DIA uses these properties to show analog controls, convert Hold-Tap and Quick Tap to milliseconds, and provide sliders with numeric inputs for the travel curve and Rapid Trigger. The metadata block is hidden in VIA. [DIA metadata specification](../../../../docs/en/dia.md#__dmk_meta-specification)

### Selecting Base/Fn Layer Pair (`DF` / `TO`)

Assign **DF(0)** or **DF(2)** in VIA/Vial Layers (Any: `0x5240` / `0x5242`). `DF` selects the base layer for the current session; held MO/HT/One-Shot and toggled layers take priority. `TO` selects a single toggled layer, clearing other toggled layers while preserving hold owners. Transparent keys fall through to `DF`. Layers 0–15 are supported; 16–31 and `TT` are rejected. System 1/2 were removed; replace legacy assignments. The former System 2 LED mode now indicates `DF(2)` (`Default layer 2`). Selection does not persist across reboot. Two unused reserved slots preserve Bluetooth keycode numbers. Adapted from TO/DF proposal [bf39l, PR #26](https://github.com/aroum/dmk/pull/26), repo license MIT; `TT` not ported.

### HHKB Settings Menu

The custom menu in `via.json` contains 9 subsections:

### 1. Scan Rate

- **Target scan rate:** target matrix scan rate — 50, 125, 250, 500, or 1000 Hz over USB.
  > [!NOTE]
  > **Bluetooth Polling Rate Limitation (Hybrid):** Over Bluetooth LE, HID report throughput is bounded by the negotiated Connection Interval (typically ~50 Hz / 20 ms). Adjusting Target scan rate in VIA/DIA applies to USB operation.
- **USB SOF phase lock (this session):** session toggle for USB SOF synchronization (enabled by default via [`HHKB_SOF_LOCK=1`](config.md#usb-sof-synchronization)).
- **ADC oversampling (4x):** enables ×4 hardware ADC oversampling at 50–500 Hz (at 1000 Hz ADC automatically uses 1×).
- **Battery ADC oversampling 4x:** separate ×4 oversampling toggle for battery operation (Hybrid only).

### 2. Behavior

#### Hold-Tap

- **Tapping term:** hold threshold for Mod-Tap / Layer-Tap (50–500 ms in 10 ms steps).
- **Permissive hold:** activates hold immediately if another key is pressed and released during the tapping term.
- **Tap preferred:** prefers tap when another key is held across the tapping term.
- **Quick tap:** double-tap hold window to repeat the tap keycode (0–500 ms in 10 ms steps; 0 disables).

#### Grave Escape

- Assign `KC_GESC` in Keymap → Special → Any.
- **Ignore modifier in reports:** strips the chosen modifier (`None`, `Alt`, `Ctrl`, `GUI`) from reports when Escape/tilde triggers.
- **Always Escape with Alt / Ctrl / GUI / Shift:** forces Escape instead of `` ` `` / `~` when the selected modifier is held.

#### Deep Press Repeat

In **HHKB Settings → Behavior → Deep Press Repeat**, enable the feature and select the key groups that should repeat faster when pressed deeply. On a normal press, the key registers immediately and the OS handles hold-to-repeat. The keyboard starts repeating at the configured rate after the key has stayed in the deep zone for 250 ms. A shorter deep tap sends only the original press. Leaving the deep zone resets the delay. Lifting the key three percentage points below the threshold returns it to normal hold behavior. Releasing the key stops the repeat.

- **Enable deep press repeat** turns the feature on or off. It is off by default.
- **Arrow keys**, **Page Up / Page Down**, and **Delete / Backspace** turn each group on or off independently.
- **Deep press threshold (%)** is a slider from 50% to 100%, in 1% steps. The default is 85%. At 100%, repeat starts at the calibrated bottom of the key's travel.
- **Deep press repeat rate (Hz)** is a slider from 5 to 60 repeats per second, in steps of one. The default is 40. On Hybrid models, the rate delivered over Bluetooth also depends on the connection.

DIA also provides a number field next to each slider. The settings apply to the keycode selected when the key was pressed, including keys on Fn layers. Held modifiers stay active during the repeat. VIA and DIA save the settings to the keyboard.

The firmware sets the delay before the first repeat. To change it, set `FIRST_REPEAT_DELAY_MS` to the desired number of milliseconds in [`modules/analog/deep_repeat/deep_repeat.c`](../../../../modules/analog/deep_repeat/deep_repeat.c), then rebuild and flash the firmware.

### 3. Calibration

Capacitance rise in Topre electro-capacitive switches can be non-linear. To accurately convert ADC readings into physical millimeters, DMK uses **5-point piecewise cubic monotonic PCHIP interpolation** with adjustable smoothing:

- **Use travel curve:** enables the 5-point travel curve (when off, a linear 4.0 mm scale is used).
- **ADC at 1 mm / 2 mm / 3 mm (%):** curve control points in % of key travel.
- **Bottom travel (mm):** full key travel depth (3.0–4.5 mm).
- **Curve smoothing:** curve smoothing factor.
- **Actuation point:** actuation travel depth (0.1–4.5 mm in 0.1 mm steps).
- **Release hysteresis:** classic-mode release hysteresis (0.1–4.5 mm; hidden when Rapid Trigger is enabled).
- **Rapid Trigger pre-calibration guard:** until user calibration is saved, RT sensitivity is floored at 0.4 mm (100 ‰) to prevent chatter.

#### Key Calibration Process

- **In DIA:** open the **Calibration** tab — it provides built-in per-key progress visualization and Start/Finish buttons, so no HID Console is needed.
- **In DIA:** the calibration button changes from **Start** to **Finish & Save** while calibration is active.
- **In VIA:** use **Configure → HHKB Settings → Calibration**. Switching tabs does not reset calibration: open **Key Tester → Test Matrix** to see pressed keys (or use **Print status to HID Console**), then return to **Calibration** and click **Finish and save**. Text statuses (such as `Curve status`) do not auto-poll in VIA — switch submenus or refresh the page to read the latest value.

1. In **VIA**, enable **Use custom calibration** (in **DIA** this toggle is enabled automatically when starting calibration) and ensure all keys are released.
2. Click **Start calibration** (or the start button on DIA's **Calibration** tab) — the keyboard captures baseline (16 scan cycles; at 1000 Hz target rate, calibration caps at 500 Hz to service USB/VIA). Calibration accepts baselines from 0 to 2000 ADC counts; peak must be ≤ 4095 and exceed baseline by more than 150 counts.
3. Between **Start calibration** and **Finish and save**, key presses are not sent as USB or Bluetooth input. Press every key to bottom-out with normal force.
4. Release all keys (in **VIA**, optionally check `[CAL] missing:` via **Print status to HID Console**) and click **Finish and save** (only positions with valid travel are updated).

Outside an explicit calibration session, baseline and peak stay fixed. Re-run calibration after swapping domes, silencing rings, or changing travel.

#### Slight Noise Near Resting Position

Readings around **5% travel when lightly touching a key or wobbling a keycap are normal**. EC sensors detect micro-movements before the actuation point (`UP` means no logical press is registered). Remove both hands from the keyboard — if messages stop, behavior is normal.

### 4. Rapid Trigger

- **Rapid Trigger:** enables continuous dynamic actuation and release tracking.
- **Press sensitivity / Release sensitivity:** travel change required to actuate or release (0.1–2.0 mm).
- **Bottom dead zone:** bottom-out dead zone (0.0–1.0 mm, default **0.5 mm**) where slight force relaxation near bottom-out does not release the key. Zero restores zero-width protection. Stored in the RT alignment byte with a validity flag (0.5 mm for legacy records).

### 5. LED

- **LED 1 (`PA8`, blue) / LED 2 (`PA9`, orange):** `Off`, `Debug heartbeat`, `Caps Lock`, `Fn layer`, `Default layer 2` (`DF(2)`).
- **Battery and Bluetooth indicator (Hybrid):** enables profile and battery level blinking on the LEDs.

### 6. Power

- **Wake with matrix:** powers down sensors and LEDs between matrix probes during sleep at **1–10 Hz** (default 1 Hz); when off, inactivity or sleep enters OFF directly.
- **Power off after sleep:** battery sleep-to-OFF timeout (default 3 min; 0 = never).
- **PC5 short press (0–0.5 s) / long press (2 s):** configurable actions (show profile, show battery, sleep, next profile, toggle last BT profile/USB, power off).
- Battery matrix period is fixed at 11 ms (~90.9 Hz). Hybrid power/sleep changes auto-save to EEPROM after ~0.5 s.

### 7. Bluetooth (Hybrid Only)

> [!NOTE]
> Settings apply to Hybrid only (in current `via.json`, the submenu is shown without `showIf`).

- **Select paired profile / Start pairing:** select profile 1–4 and pair (optionally replacing an existing bond).

#### Bluetooth Keycodes

Assign in the **Custom** tab in VIA/DIA (or via **Any** / **Custom** in Vial):

| Keycode          | Code            | Action                                                       |
| ---------------- | --------------- | ------------------------------------------------------------ |
| **BT Select 1–4**| `0x7E00`–`0x7E03`| Select saved profile 1–4                                     |
| **BT Pair 1–4**  | `0x7E04`–`0x7E07`| Start pairing in slot 1–4                                    |
| **BT Battery**   | `0x7E08`        | Indicate battery level on orange LED                         |
| **BT Power Off** | `0x7E09`        | Enter OFF                                                    |
| **BT Sleep**     | `0x7E0A`        | Enter sleep (or OFF if matrix wake is disabled)              |
| **BT Clear**     | `0x7E0B`        | Clear pairings                                               |
| **BT Pair Last** | `0x7E0D`        | Pair last profile                                            |
| **BT Profile**   | `0x7E0E`        | Show active profile number on blue LED                       |
| **BT Next**      | `0x7E0F`        | Next Bluetooth profile                                       |
| **BT / USB**     | `0x7E10`        | Toggle between last Bluetooth profile and USB                |

#### Bluetooth HID Limits

Over Bluetooth, DMK sends 6KRO keyboard reports and consumer codes over SPI to stock Nordic nRF52832. Mouse, gamepad, MIDI, Raw HID (`VIA`/`Vial`), and HID Console work over USB only.

When Bluetooth output is selected, Hybrid routes consumer/media reports to stock Nordic even on USB power. When USB output is selected, normal USB transport is used.

The factory BLE map supports **32 consumer codes** (volume, mute, play/pause, tracks, stop, eject, brightness, browser controls). DMK encodes all 32 codes into a 4-byte bitmask (packet `0x02`) without modifying Nordic firmware (adapted from [l3tnun/hhkb_hybrid](https://github.com/l3tnun/hhkb_hybrid), [LICENSE.protocol](../../modules/hybrid/LICENSE.protocol)).

Supported HID Consumer usage IDs (hex): `006F`, `0070`, `0030`, `00B7`, `00E2`, `00E9`, `00EA`, `00B8`, `0087`, `018A`, `0192`, `0088`, `0196`, `0221`, `0223`, `0224`, `0225`, `0226`, `0227`, `022A`, `00CD`, `00B5`, `00B6`, `0153`, `0154`, `0155`, `0206`, `00B2`, `00B3`, `00B4`, `0003`, `0152`.

Presses and releases share an ordered FIFO; transport switch and sleep/OFF clear both states. On FIFO overflow due to radio delay, DMK resyncs the latest state.

### 8. SOCD

**SOCD** (*Simultaneous Opposing Cardinal Directions*) resolves conflicts when opposing movement keys on the same axis are pressed simultaneously (e.g. **A** and **D**, or **W** and **S**).

Open **HHKB Settings → SOCD** in VIA or DIA. Disabled by default. When enabled, firmware independently handles **A/D** and **W/S** pairs from the active keymap, with selectable resolution mode (Last Input Priority, Neutral, or fixed priority) and switch delay (`0–31 ms`).

### 9. Debug

- **Firmware Version:** displays firmware version (`DMK_FW_VERSION`, separate from HFB container version like `A4.50`).
- **Diagnostic Channels & SOF Lock:** toggles for `Analog Matrix Diagnostics`, `Calibration Diagnostics`, `Polling Rate Diagnostics`, `VIA Telemetry Diagnostics`, `USB Report Diagnostics`, `EEPROM Write Diagnostics`, and session `USB SOF phase lock` — formats and tools are documented in [Debug & Diagnostics](debug.md).
- **Reset DMK Data & Return to Stock Bank 1:** set `DIP 6` to `OFF`, enable **Arm reset / stock recovery**, and choose:
  - **Erase DMK EEPROM and restart:** clears recognized DMK calibration, curves, settings, Grave Escape flags, keymap, macros, and combos via the [DIP 5+DIP 6](backup-restore.md#dip-5--dip-6) routine (preserving factory PFU calibration and Bank 2 firmware), then reboots DMK with defaults.
  - **Return to stock Bank 1:** preserves DMK EEPROM, updates PFU boot metadata, and erases the first 128-byte DMK vector page in Bank 2 (same as [`DIP 6` recovery](backup-restore.md#dip-6)).
  - To clear settings and return to stock, click **Erase DMK EEPROM and restart** first, reconnect in VIA/DIA after reboot, re-arm, and click **Return to stock Bank 1**. Executes 150 ms after confirmation.
