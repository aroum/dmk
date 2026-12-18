**Language / Язык:** [English](vial.md) | [Русский](../ru/vial.md)

**Documentation / Документация:** [Build](build.md) • [Config](config.md) • [Keycodes](keycodes.md) • [Keymap](keymap.md) • [Pins](pins.md) • [VIA/DIA/Vial](vial.md) • [DIA](dia.md) • [Modules](modules.md) • [MIDI](midi.md) • [Wizard](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/editor/wizard.html)

---

# VIA / DIA / Vial Integration Guide

Vial is an open-source, cross-platform GUI application for configuring keyboard layouts, macros, and settings in real-time. This guide explains how to build and configure `dmk` with Vial support.

---

## Enabling Vial Support

Vial support can be enabled in two ways:

1. **Via Keyboard Configuration File**: Add `#define VIAL` in your keyboard's `config.h` (e.g., in [keyboards/corne/config.h](../../keyboards/corne/config.h)). This is the preferred method because it preserves the configuration directly in your layout source code.
2. **Via CMake Build Option**: Pass `-DVIAL=ON` when configuring the build.

When Vial support is enabled, a secondary **Raw HID** USB interface is initialized to communicate with the Vial GUI.

### Build Commands Examples

- **Build using settings in `config.h`** (if `#define VIAL` is present):

  ```bash
  ./build_all.sh -b corne --mcu rp2040 -c --uf2
  ```

- **Build specifying the CMake flag explicitly**:

  ```bash
  cmake -DVIAL=ON -DKEYBOARD=corne -DMCU=rp2040 build && cmake --build build
  ```

---

## Protocol Selection: Vial (v9) vs VIA v3 (v12)

`dmk` supports two GUI configurator targets:

1. **Vial GUI (default, protocol version 9)**:
   - Enabled via `#define VIAL` in `config.h`.
   - Used with the official desktop Vial application or [vial.rocks](https://vial.rocks/) web client.
   - The layout definition (`vial.json`) is compressed and embedded directly in firmware, requiring no side-loaded layout definitions.
   - Unlocks full feature support: dynamic combos, dynamic macros, and layer-specific rotary encoder mapping.

2. **VIA v3 (protocol version 12, usevia.app)**:
   - Enabled via `#define VIA_V3` in `config.h`.
   - Used for connecting to the official [usevia.app](https://usevia.app/) web interface.
   - Reports protocol 12 (`0x000C`) on version requests to unlock VIA v3 menus.
   - Protocol version can also be explicitly overridden using `#define VIA_PROTOCOL_VERSION 0x000C`.

> [!IMPORTANT]
> **Protocol Choice: Either Vial or VIA v3 (Mutually Exclusive)**:
> In `config.h` (and via the switcher at the top of Step 5 in the DMK Web Wizard), select **strictly one of the two modes**:
>
> **Option 1: Vial (Default & Recommended)**
>
> ```c
> #define VIAL
> ```
>
> _Reports VIA Protocol 9. The layout definition `vial.json` is LZMA-compressed and embedded into controller flash. Works out-of-the-box in the desktop Vial app and on https://vial.rocks without uploading files._
>
> **Option 2: VIA v3 (Compatibility for usevia.app)**
>
> ```c
> #define VIA_V3
> ```
>
> _Reports VIA Protocol 12. Required for the official https://usevia.app web configurator._
>
> Unlike Vial, the VIA v3 specification supports creating custom controls in the keyboard JSON definition. These can be used, for example, for calibrating HE and EC switches, adjusting actuation points, and setting up [Rapid Trigger](modules.md#5-custom-matrix-drivers-hall-effect-rapid-trigger-mux-trackballs). This functionality is supported in [DIA](dia.md) and the official web client https://usevia.app.

### Dynamic Firmware Version Query (VIA v3)

In VIA v3 mode, the keyboard firmware reports its exact build version dynamically to VIA via the custom value protocol (`0x08`, Channel 0, ID 28).

- **Source of truth:** The version string is compiled directly into the binary firmware image (`DMK_FW_VERSION`) by CMake during the build process, never hardcoded in the `via.json` file.
- **CalVer releases:** Official releases built from git tags use standard [CalVer format](build.md#firmware-versioning-calver) (e.g., `26.11.15`).
- **Nightly / Dev builds:** Automated and local development builds use the date and short git commit hash (e.g., `26.11.15-b8c21fe`).
- **VIA Debug menu:** In the VIA web configurator, navigating to **Debug** shows **Firmware Version**, which automatically queries the controller via WebHID and displays the runtime version.
- **USB Device Descriptor:** In VIA v3 builds, this version string also serves as the USB Serial Number descriptor, making it visible in OS device managers and browser connection dialogs.

---

## How it Works

1. **Layout Definition (`vial.json` or `via.json`)**:
   A keyboard directory (e.g., `keyboards/corne/`) may contain `vial.json` and/or `via.json`:
   - When `config.h` defines `#define VIA_V3`, CMake automatically picks `via.json` (falling back to `vial.json` if missing, or auto-generating `via.json` if neither exists).
   - When `config.h` defines `#define VIAL`, CMake picks `vial.json` (falling back to `via.json` if missing, or auto-generating `vial.json` if neither exists).
     This allows you to store both layout definitions in the same keyboard folder and switch seamlessly via your configuration file.

2. **Automatic Compression**:
   The CMake build system automatically invokes a Python tool (`tools/vial/compress.py`) to compress the selected layout definition (`via.json` or `vial.json`) using LZMA (`FORMAT_ALONE` container format). CMake writes any automatically generated JSON and the generated C header `vial_generated.h` to the build directory. The header contains:
   - `vial_keyboard_def[]`: The compressed JSON layout array.
   - `vial_keyboard_id[]`: A stable 8-byte ID hashed from the layout file.

3. **Dynamic Keymap & EEPROM Storage**:
   On startup, the firmware initializes the keymap and loads saved settings from the platform’s persistent storage, when available.
   - All matrix key resolution logic reads from the writeable dynamic keymap.
   - Vial can instantly edit any keycode on-the-fly.
   - Configuration changes (keymap, macros, and RGB settings) are saved by the platform’s storage implementation. Built-in implementations exist for Milandr, Baikal, nRF52840, RP2040 and RP2350. HHKB Pro and Le Capybara provide their own storage implementations.

---

## Persistent settings on RP2040 / RP2350

Vial/VIA settings use an append-only snapshot journal in two 8 KiB Flash banks. A snapshot contains the existing configuration data and a 256-byte header with generation and checksums. The header is written last, after reading back the payload. On boot DMK loads the newest valid snapshot; an interrupted save leaves the preceding committed snapshot available. Identical settings cause no Flash writes.

Several snapshots can fit in a bank, depending on configuration size. Only when that bank fills does DMK erase the other bank and start there. Erase operations are still blocking, with interrupts disabled for one 4 KiB sector at a time; this is not an asynchronous Flash driver. Wear is spread across both banks, but save latency and erase frequency depend on snapshot size.

The last **24 KiB** of Flash is reserved: the original Vial sector (last 4 KiB, read-only migration source), the Hall-calibration sector (unchanged), and the two journal banks (16 KiB). The linker rejects firmware overlapping this reservation, and the writer also checks the application boundary. Existing layouts migrate on the next save. Downgrading to older firmware reads its old snapshot and does not see later journal edits. Custom Flash owners must use the shared allocation map in [flash_storage.h](../../dmk_core/include/flash_storage.h). The current RP ports run one CPU core; enabling SMP requires cross-core Flash lockout first.

## RGB Lighting Integration

`dmk` supports WS2812 RGB underglow/backlight control directly through the Vial GUI:

- **Supported MCUs**: RP2040 / RP2350 (using [PIO](modules.md#7-programmable-io-pio-on-raspberry-pi-pico--rp2350)), nRF52840 (using SPIM), Milandr, and Baikal.
- **Features**: Toggle lighting, adjust brightness, change solid color (Hue & Saturation), and save/load settings to/from EEPROM.
- **Configuring RGB**:
  - Define `RGB_NUM` (number of LEDs) and `RGB_PIN` in your keyboard's `config.h` (e.g., in [keyboards/pncateho/config.h](../../keyboards/pncateho/config.h)).
  - Optional: Define `RGB_MAP` to map logical indexes to physical LED indexes.

### Supported RGB Effects

While the Vial interface shows the full list of standard Vial animations, `dmk` implements an optimized subset of effects to save flash space. Only the first index of each animation type is supported:

1. **Solid Color** (`RGBLIGHT_MODE_STATIC_LIGHT`)
2. **Breathing 1** (`RGBLIGHT_MODE_BREATHING`)
3. **Rainbow Mood 1** (`RGBLIGHT_MODE_RAINBOW_MOOD`)
4. **Rainbow Swirl 1** (`RGBLIGHT_MODE_RAINBOW_SWIRL`)
5. **Snake 1** (`RGBLIGHT_MODE_SNAKE`)
6. **Knight 1** (`RGBLIGHT_MODE_KNIGHT`)
7. **Christmas** (`RGBLIGHT_MODE_CHRISTMAS`)
8. **Gradient 1** (`RGBLIGHT_MODE_STATIC_GRADIENT`)

> [!NOTE]
> Other variations shown in Vial (such as _Breathing 2–4_, _Rainbow Mood 2–3_, _Rainbow Swirl 2–6_, _Snake 2–6_, _Knight 2–3_, _Gradient 2–10_, _RGB Test_, and _Alternating_) are **not implemented** and will not animate.

---

## Vial Features Support Matrix

Here is the current implementation status of various Vial / VIA features in `dmk`:

| Vial / VIA Feature         | Status in dmk | Description / Limitations                                                                                                                                                                    |
| -------------------------- | ------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Dynamic Keymap**         | Supported     | Configurable in real-time. Changes persist in Flash/EEPROM (supported across all built-in MCUs, HHKB Pro, and Le Capybara) when saved.                                                     |
| **Layers**                 | Supported     | Up to 16 layers total (`DYNAMIC_KEYMAP_MAX_LAYERS` defaults to `8` unless overridden in `config.h`).                                                                                       |
| **Matrix Tester**          | Supported     | Works out of the box using the standard VIA/Vial protocol.                                                                                                                                   |
| **RGB Lighting**           | Supported     | Supports toggle, brightness, animation speed, and 8 standard Vial effects/animations.                                                                                                        |
| **Security (Lock/Unlock)** | Simplified    | Keymap locking features are bypassed (the keyboard is always unlocked).                                                                                                                      |
| **Macros**                 | Supported     | Dynamic Macro configuration (up to 16 macros, 2048 bytes buffer) supported via the Vial GUI.                                                                                                 |
| **Mousekeys**              | Supported     | Mouse buttons, 2D cursor motion (with smooth acceleration physics), and wheel scrolling (vertical & horizontal pan) assignable in Vial GUI (v6 protocol, `0xED01`–`0xED13` mapped to `dmk`). |
| **Encoders**               | Supported     | Rotary encoders (clockwise & counter-clockwise actions per layer) configurable in Vial GUI via `vial_get_encoder` and `vial_set_encoder` with EEPROM persistence.                            |
| **Tap Dance**              | Not Supported | Dynamic Tap Dance configuration via the Vial GUI is disabled.                                                                                                                                |
| **Combos**                 | Supported     | Dynamic Combo (chording) configuration (up to 8 combos, up to 4 keys per combo) supported via the Vial GUI.                                                                                  |
| **Key Overrides**          | Not Supported | Key override features are disabled.                                                                                                                                                          |

---

## Mousekeys & Movement Support

`dmk` implements full USB HID Mousekeys emulation integrated into the Vial protocol (protocol v6, keycodes `0xED01`–`0xED13`):

- **2D Cursor Motion**: Supports continuous, fluid directional movement (`KC_MS_UP`, `KC_MS_DOWN`, `KC_MS_LEFT`, `KC_MS_RIGHT`).
- **Smooth Acceleration Physics**: Instead of abrupt static steps, `dmk` utilizes dynamic acceleration math (`MOUSEKEY_TIME_TO_MAX`, `MOUSEKEY_BASE_SPEED`, and `MOUSEKEY_MAX_SPEED`) to ramp cursor velocity progressively, providing pinpoint precision at first press and fast traversal over long holds.
- **Mouse Buttons**: Up to 5 discrete mouse buttons (`KC_MS_BTN1` through `KC_MS_BTN5`) for left, right, middle, back, and forward clicks.
- **Wheel Scrolling & Panning**: Supports vertical scrolling (`KC_MS_WH_UP`, `KC_MS_WH_DOWN`) and horizontal panning (`KC_MS_WH_LEFT`, `KC_MS_WH_RIGHT`).
- **Dynamic Acceleration Profiles**: On-the-fly acceleration switching via `KC_MS_ACCEL0`, `KC_MS_ACCEL1`, and `KC_MS_ACCEL2`.

---

## Rotary Encoders Support

Physical rotary encoders are first-class citizens in `dmk` and can be remapped directly in Vial:

- **Per-Layer Actions**: Each encoder supports independent actions for clockwise (CW) and counter-clockwise (CCW) rotations on every layer.
- **Vial GUI Customization**: Configurable in real time via Vial's encoder interface (`vial_get_encoder` and `vial_set_encoder` commands) or VIA (`0x14`/`0x15`).
- **Synthetic Pulse Generation**: Each detent produces a debounced 20ms pulse with immediate release on rapid subsequent rotations, preventing key stickiness during fast continuous spinning.
- **Layer Transparency**: If an encoder key is unassigned or set to transparent (`K_TRNS` / `0x0001`) on an upper active layer, `dmk` falls through down the active layer stack until an assigned action is resolved.
- **Persistence**: Remapped encoder actions are written to EEPROM or onboard flash when saving in Vial.

---

## Security & Matrix Tester

- **Vial Lock**: The lock feature is intentionally bypassed (`VIAL_GET_UNLOCK_STATUS` always reports unlocked), making real-time layout adjustments frictionless.
- **Matrix Tester (macOS vs Windows)**:
  - **Windows**: Matrix Tester works immediately out-of-the-box via `hid.dll`.
  - **macOS Considerations**:
    - `vial-gui` calls `grabKeyboard()` to prevent keystrokes from typing into other windows while testing. Under macOS (Catalina through Sequoia), global keyboard grabbing requires explicit permission under **System Settings → Privacy & Security → Input Monitoring** (or **Accessibility**). Without this permission, the Qt application may fail to intercept inputs or stall.
    - `dmk` incorporates response queuing for the Raw HID interface so that the high polling rate of Matrix Tester (50–100 Hz) does not drop packets even if the USB IN endpoint is momentarily busy.
    - If desktop `vial-gui` encounters permission limitations on macOS, the [Vial WebHID Client](https://vial.rocks/) in a Chromium-based browser can be used as an alternative without requiring OS-level keyboard grab permissions.

---

## Testing

1. Connect the keyboard to your PC.
2. Go to the [Vial Web Client](https://vial.rocks/) or download the desktop app.
3. Click "Start Vial" and select the detected keyboard.
4. Modify any key or adjust RGB settings in the GUI and check that it instantly registers on your keyboard!

## Additional settings in Vial

Add `#define VIAL_SETTINGS` to a Vial keyboard configuration or pass it at build time (note: `VIAL_SETTINGS` is disabled when `HHKB_COMPACT_STORAGE` is active).

```bash
./build_all.sh -b kabarga --mcu nrf52840 -d MINI,VIAL_SETTINGS
```

Vial lists settings for enabled features. DMK supports [Tapping Term](keymap.md#hold-tap),
Permissive Hold, Quick Tap Term, combo term, [One-Shot timeout](keymap.md#sticky-keys-one-shot), cursor and
wheel settings, and Vial macro tap delay. Permissive Hold follows DMK's
hold-on-interrupt policy. Settings persist with the keymap. Resetting these settings
restores the build defaults and preserves the keymap.
