**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

---

# DMK Firmware

![logo](logo.png)

A lightweight, modern, and highly modular keyboard firmware designed for cross-platform MCU compatibility.

**Documentation:** [Build](docs/en/build.md) • [Config](docs/en/config.md) • [Keycodes](docs/en/keycodes.md) • [Keymap](docs/en/keymap.md) • [Pins](docs/en/pins.md) • [Vial](docs/en/vial.md) • [DIA](docs/en/dia.md) • [Modules](docs/en/modules.md) • [MIDI](docs/en/midi.md)

## Tools

- **[DIA](https://aroum.github.io/dmk/tools/dia.html)** configures a connected DMK keyboard over VIA or Vial. For analog keyboards it adds live key travel, guided per-key calibration, and clearer actuation and Rapid Trigger controls.
- **[Config Wizard](https://aroum.github.io/dmk/tools/editor/wizard.html)** designs keyboard layouts and generates DMK firmware configuration files and VIA/DIA definitions.

## Features

### Hardware & Platform Support

- **Cross-MCU Architecture**: Single unified core codebase supporting multiple microcontrollers:
  - **Milandr K1986BE92FI**
  - **Raspberry Pi RP2040 / RP2350**
  - **Nordic Semiconductor nRF52840**
  - **Baikal BE-U1000**
- **External Modules & Extensions**: Flexible peripheral and driver architecture via CMake `-DDMK_MODULES` and lifecycle hooks (`hooks.h`) without modifying core code.
- **Split Keyboard Support**: Hardware and software (bit-bang/UART) split communication between halves.
- **6KRO (6-Key Roll Over)**: Reliable USB HID reporting allowing up to 6 concurrent keypresses plus modifiers.
- **FreeRTOS Integration**: Built on top of FreeRTOS for preemptive multi-tasking, reliable scanning, and clean event-driven queues.

### Advanced Layout & Keymap Features

| Feature                   | Code / Macro                                         | Description                                                                                          |
| :------------------------ | :--------------------------------------------------- | :--------------------------------------------------------------------------------------------------- |
| **Nested Layers**         | `K_TRNS`, `0..15`                                    | Up to 16 active stacked layers with transparent fallback resolution                                  |
| **Momentary Switch**      | `MO(layer)`, `L_0..L_15`                             | Activates a layer while held down                                                                    |
| **Layer Toggle**          | `TG(layer)`                                          | Toggles a layer state on or off                                                                      |
| **Default Layer**         | `DF(layer)`                                          | Sets the persistent base/default layer                                                               |
| **One-Shot (Sticky)**     | `OS(K_LSFT)`, `OS(layer)`                            | Activates a modifier or layer for the next single keypress                                           |
| **Hold-Tap**              | `HT(hold, tap)`                                      | Sends one keycode on quick tap and another (or layer/mod) on hold                                    |
| **Modified Key**          | `MK(mod, key)`                                       | Sends a keycode combined with a modifier mask (e.g., `Shift + D`)                                    |
| **Physical Chords**       | `my_chords[]`                                        | Triggers custom macros/actions when multiple keys are pressed together                               |
| **Multi-Step Macros**     | `M(index)`                                           | Executes sequences of key-down, key-up, and precise millisecond delays                               |
| **Layer & Language Sync** | `M(index)` + `TG(layer)`                             | Macros can trigger OS language hotkeys (`Shift+Alt`) and toggle layers for separate language keymaps |
| **Mouse Keys**            | `MS_UP`, `MS_BTN1`                                   | Full mouse cursor movement, button clicks, and scrolling from keys or modules                        |
| **DirectInput Gamepad**   | `GP_A`, `GP_DPAD_UP`, `GP_BTN(n)`                    | 32 buttons, 8-directional D-Pad, and 6 analog axes mapped to keys or modules                         |
| **USB MIDI**              | `MIDI_NOTE_C_4`, `MIDI_CHANNEL_1`, `MIDI_CHANNEL_UP` | Send MIDI notes, CC, and Pitch Bend over USB MIDI with channel switching                             |
| **Rotary Encoders**       | `ENCODER_PINS_A`, `ENCODER_PINS_B`, `encoder_keymap` | Hardware rotary encoder support with per-layer clockwise/counter-clockwise actions                   |
| **Vial & VIA Support**    | `#define VIAL` / `#define VIA_V3`                    | Real-time layout editing via Vial GUI (protocol 9) or VIA v3 Custom UI (protocol 12)                 |

---

## Codebase Size Comparison

DMK is not the most feature-rich firmware, and that is an intentional decision. The project does not aim to fully replicate all the functionality of QMK/ZMK/TMK/RMK/KMK, where the codebase size has grown significantly due to an excess of rarely used features.

DMK focuses on a limited set of features that is sufficient for 99% of users. At the same time, thanks to the simplicity and transparency of the code, any missing functionality can easily be added independently.

Thanks to this approach, support for new microcontrollers can be added very quickly and easily (the main requirement is FreeRTOS support). For example, support for Milandr and Baikal MCUs was added.

Below is a comparison of the codebase size of DMK and other firmwares. Measured in source lines of code (SLOC) — only `.c`, `.h`, `.cpp`, `.rs` files are included; documentation, configs, third-party libraries, and auto-generated files are excluded.

The DMK row counts `dmk_core` and the built-in `platforms` with `python3 tools/count_sloc.py`. Keyboard modules are outside this count. Ratios use the existing approximate counts for the other projects.

| Project                                                    | Language | SLOC   | Relative to DMK | Modularity |
| :--------------------------------------------------------- | :------- | :----- | :-------------- | :--------- |
| **DMK** (10,071 core + 2,912 platforms)                    | C        | 12,983 | 1× (100%)       | ✓          |
| [KMK](https://github.com/KMKfw/kmk_firmware) (kmk)         | Python   | ~7.6K  | 0.6× (59%)      | ✓          |
| [JMK](https://github.com/JanLunge/jmk) (crates + firmware) | Rust     | ~10.8K | 0.8× (83%)      | ✗          |
| [ZMK](https://github.com/zmkfirmware/zmk) (app)            | C        | ~24.5K | 1.9× (189%)     | ✓          |
| [TMK](https://github.com/tmk/tmk_keyboard) (tmk\_core)     | C        | ~33K   | 2.5× (254%)     | ✗          |
| [RMK](https://github.com/HaoboGu/rmk)                      | Rust     | ~54K   | 4.2× (416%)     | ✗          |
| [QMK / Vial-QMK](https://github.com/vial-kb/vial-qmk)      | C        | ~76K   | 5.9× (585%)     | ✓          |

---

## Roadmap & Planned Features

Below is our current development roadmap:

- [x] **Physical Rotary Encoders**
- [ ] **OLED Display Support**
- [ ] **E-Ink Display Support**
- [ ] **Memory LCD Display Support**
- [x] **Implement mousekeys and trackball/mouse API**
- [x] **Standard HID Gamepad (DirectInput)**

### Bluetooth (BLE) Policy

Full BLE support is explicitly out of scope:

- **Minimal Codebase**: Adding BLE stacks and power management multiplies codebase size. DMK prioritizes simplicity.
- **Wired Focus**: USB operation doesn't require complex low-power sleep state machines.
- **Focus on Unique MCUs**: DMK targets platforms lacking keyboard firmwares (Milandr, Baikal). For nRF52 BLE, solutions like ZMK or RMK already exist.

If wireless capability is needed, it can be offloaded to an external Bluetooth module over UART without complicating the core.
