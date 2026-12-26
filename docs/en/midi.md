**Language / Язык:** [English](midi.md) | [Русский](../ru/midi.md)

**Documentation / Документация:** [Build](build.md) • [Config](config.md) • [Keycodes](keycodes.md) • [Keymap](keymap.md) • [Pins](pins.md) • [VIA/DIA/Vial](vial.md) • [DIA](dia.md) • [Modules](modules.md) • [MIDI](midi.md) • [Wizard](https://aroum.github.io/dmk/wizard/)

---

# MIDI Support

The firmware supports sending MIDI messages (Notes, Control Change, Pitch Bend, Octave/Channel/Transpose controls) directly from keypresses and rotary encoders.

## MIDI Configuration and Compilation

MIDI support is flexible and can be customized in the keyboard's `config.h` using the following definitions:

- `#define MIDI_USB` (or `#define MIDI_ENABLE`, `#define MIDI_JACK`, or `-DMIDI=ON` in CMake): Enables USB MIDI class support (via unified TinyUSB across all microcontrollers: RP2040, RP2350, nRF52840, Milandr K1986BE92FI/QI, Baikal).
- **MIDI Jack Module (`keyboards/omsk/modules/midi_jack`)**: Modular physical MIDI port (DIN-5 / TRS Jack) support over hardware UART (31250 baud). Automatically included when building `omsk` or manually via `-m midi_jack`.
- `#define MIDI_THRU`: (When using the MIDI Jack module) automatically forwards incoming MIDI bytes from the input port to the output port.

### Physical MIDI Port Pin Configuration (`config.h`)

When using the `midi_jack` module, define the UART TX and RX pins in `config.h`:

```c
#define PIN_MIDI_JACK_OUT GPIO0 // Transmit pin (TX)
#define PIN_MIDI_JACK_IN  GPIO1 // Receive pin (RX)
```

Example build command for `omsk` (MIDI Jack module is auto-discovered):

```bash
./build_all.sh -b omsk -d MIDI_USB -c
```

If neither `MIDI_USB` nor a MIDI module is enabled, all MIDI features and descriptors are omitted, keeping the core binary size as small as possible.

### HHKB Professional Classic MIDI Layout

Enable USB MIDI on HHKB Professional Classic and Classic Type-S (ANSI and JIS) with `HHKB_MIDI`. Build examples and keymap reset instructions are in the [HHKB build guide](../../keyboards/hhkb_pro/docs/en/build.md#classic-usb-midi).

Press **Fn + Space** to switch between typing and MIDI. Hold **Fn** on the MIDI layer to access additional controls.

- **Notes** send Note On with velocity measured from press speed. Faster presses produce higher velocity. Releasing the key sends Note Off.
- **MOD** and **SUST** send continuous values from key travel on CC1 (modulation) and CC64 (sustain), respectively. The instrument determines whether CC64 supports half-pedaling.
- **PB−** and **PB+** bend down and up in proportion to travel. If both keys are held, their depths subtract. Equal depths or releasing both returns the bend to center.
- **TR−/TR+**, octave and MIDI channel controls, resets, and **ALL OFF** are digital actions. Press depth has no effect on them.

**ANSI MIDI**

![HHKB Classic ANSI MIDI](../assets/midi/hhkb-ansi-midi.png)

**ANSI MIDI Fn**

![HHKB Classic ANSI MIDI Fn](../assets/midi/hhkb-ansi-midi-fn.png)

**JIS MIDI**

![HHKB Classic JIS MIDI](../assets/midi/hhkb-jis-midi.png)

**JIS MIDI Fn**

![HHKB Classic JIS MIDI Fn](../assets/midi/hhkb-jis-midi-fn.png)

Load the [DLE layout project](../../keyboards/hhkb_pro/hhkb_professional_classic_midi.dmk.json) to inspect either variant.

### Mapping Fixed MIDI CC Values to Keys

In your static keymap in `config.h`, you can map a key to send a specific MIDI CC value on press and `0` on release using the `MIDI_CC(cc, value)` macro:

- **Key Press**: Sends a MIDI CC message with number `cc` (0–127) and value `value` (0–127).
- **Key Release**: Sends a MIDI CC message with number `cc` and value `0`.

The following manual mapping macros are also available:

- `MIDI_CC_X_VAL_127(cc)`: Sends value 127 on press, and 0 on release for CC `cc`.
- `MIDI_CC_X_TOGGLE(cc)`: Toggles CC `cc` parameter state between 127 and 0 on each press.

Example usage in keymap:

```c
MIDI_CC(10, 127),     // Sends CC 10 with value 127 on press, and value 0 on release
MIDI_CC_X_VAL_127(11), // Same as above for CC 11
MIDI_CC_X_TOGGLE(12),  // Toggles state of CC 12 (127 -> 0 -> 127) on press
```

## MIDI Keycodes

Standard MIDI keycodes are supported:

- **Notes**: `MIDI_NOTE_C_0` to `MIDI_NOTE_B_5` (6 octaves of notes, dynamically transposed by octave/transpose controls).
- **Octave Controls**: `MIDI_OCTAVE_DOWN` / `MIDI_OCTAVE_UP` and direct octave selection (`MIDI_OCTAVE_N2` to `7`).
- **Transpose Controls**: `MIDI_TRANSPOSE_DOWN` / `MIDI_TRANSPOSE_UP` and direct transpose selection.
- **Velocity Controls**: `MIDI_VELOCITY_DOWN` / `MIDI_VELOCITY_UP` and direct velocity selection (`0` to `10`).
- **Channel Controls**: `MIDI_CHANNEL_DOWN` / `MIDI_CHANNEL_UP` and direct channel selection (`1` to `16`).
- **Other Controls**:
  - `MIDI_ALL_NOTES_OFF`: Sends a panic message to turn off all playing notes.
  - `MIDI_SUSTAIN` / `MIDI_PORTAMENTO` / `MIDI_SOSTENUTO` / `MIDI_SOFT` / `MIDI_LEGATO`: Standard MIDI pedals / CC actions.
  - `MIDI_PITCH_BEND_DOWN` / `MIDI_PITCH_BEND_UP`: Pitch bend wheel simulation.

## Advanced MIDI & DIA/VIA/Vial Integration

Advanced MIDI mapping is fully integrated with [**DIA**](dia.md) / [**VIA / Vial**](vial.md).

### Custom MIDI CC Increment & Decrement

DIA/VIA/Vial allows you to map keys or encoder rotations to increment or decrement absolute MIDI Control Change (CC) parameters:

- **MIDI CC 0-15 Inc**: `MIDI_CC_X_INC` (values `0x7E00` to `0x7E0F`)
- **MIDI CC 0-15 Dec**: `MIDI_CC_X_DEC` (values `0x7E10` to `0x7E1F`)
- **MIDI CC 0-15 Val 127**: `MIDI_CC_X_VAL_127` (values `0x7E20` to `0x7E2F`)
- **MIDI CC 0-15 Toggle**: `MIDI_CC_X_TOGGLE` (values `0x7E30` to `0x7E3F`)

These are available in the **Custom** tab in the DIA/VIA/Vial GUI.

### Encoder Setup (Absolute CC Mode)

To set up an encoder to control a CC value (e.g. Volume/CC 10) in absolute mode:

1. Map the **Clockwise (CW)** rotation of the encoder to `MIDI CC 10 Inc`.
2. Map the **Counter-Clockwise (CCW)** rotation of the encoder to `MIDI CC 10 Dec`.

The encoder will track the absolute value of CC 10 (0 to 127, starting at 64) and transmit the exact absolute value upon rotation.

### MIDI Keycode Reference Table

| Group / Function        | Keycode / Format                                                                    | Value Range               | Description                                             |
| ----------------------- | ----------------------------------------------------------------------------------- | ------------------------- | ------------------------------------------------------- |
| **Notes**               | `MIDI_NOTE_C_0` .. `MIDI_NOTE_B_5`                                                  | 6 octaves (72 notes)      | Plays note at current velocity                          |
| **Octave Selection**    | `MIDI_OCTAVE_N2` .. `MIDI_OCTAVE_7`                                                 | -2 to 7                   | Sets the base octave for notes                          |
| **Octave Shift**        | `MIDI_OCTAVE_DOWN` / `MIDI_OCTAVE_UP`                                               | —                         | Lowers or raises base octave by 1                       |
| **Transpose Selection** | `MIDI_TRANSPOSE_N6` .. `MIDI_TRANSPOSE_6`                                           | -6 to 6 semitones         | Shifts pitch transposition                              |
| **Transpose Shift**     | `MIDI_TRANSPOSE_DOWN` / `MIDI_TRANSPOSE_UP`                                         | —                         | Lowers or raises transposition by 1 semitone            |
| **Velocity Selection**  | `MIDI_VELOCITY_0` .. `MIDI_VELOCITY_10`                                             | 0 to 127                  | Sets the key velocity (strength)                        |
| **Velocity Shift**      | `MIDI_VELOCITY_DOWN` / `MIDI_VELOCITY_UP`                                           | —                         | Decreases or increases velocity                         |
| **Channel Selection**   | `MIDI_CHANNEL_1` .. `MIDI_CHANNEL_16`                                               | channels 1–16             | Sets the active MIDI channel                            |
| **Channel Shift**       | `MIDI_CHANNEL_DOWN` / `MIDI_CHANNEL_UP`                                             | —                         | Decreases or increases active channel number            |
| **Pitch Bend**          | `MIDI_PITCH_BEND_DOWN` / `MIDI_PITCH_BEND_UP`                                       | —                         | Modulates pitch downwards or upwards                    |
| **CC Effects**          | `MIDI_SUSTAIN` / `MIDI_PORTAMENTO` / `MIDI_SOSTENUTO` / `MIDI_SOFT` / `MIDI_LEGATO` | —                         | Standard MIDI CC effect controls (pedals, legato, etc.) |
| **Panic**               | `MIDI_ALL_NOTES_OFF`                                                                | —                         | Turns off all currently sounding notes                  |
| **CC Increment (DIA/VIA/Vial)** | `MIDI_CC_X_INC`                                                                     | X = 0 .. 15               | Increments absolute CC X value by 1 on press            |
| **CC Decrement (DIA/VIA/Vial)** | `MIDI_CC_X_DEC`                                                                     | X = 0 .. 15               | Decrements absolute CC X value by 1 on press            |
| **CC Toggle**           | `MIDI_CC_X_TOGGLE(cc)` / `MIDI_CC_X_TOGGLE`                                         | cc = 0 .. 15              | Toggles CC parameter `cc` between 127 and 0 on press    |
| **CC Static Trigger**   | `MIDI_CC_X_VAL_127(cc)` / `MIDI_CC_X_VAL_127`                                       | cc = 0 .. 15              | Sends 127 on press, and 0 on release                    |
| **Static CC (Key)**     | `MIDI_CC(cc, value)`                                                                | cc: 0..127, value: 0..127 | Sends `value` on press, and `0` on release              |
