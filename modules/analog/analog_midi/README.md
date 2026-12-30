# Analog MIDI (`modules/analog/analog_midi`)

Hardware-independent analog MIDI helper for DMK. It converts normalized key travel (`0..1000` permille) into:

1. **Velocity-sensitive Note-On values (`1..127`)** measured from the key's press speed between a start threshold and the actuation point.
2. **Continuous Mod Wheel (`CC 1`, `0..127`)** mapped from key travel with a deadzone and output hysteresis.

## How It Works

### Velocity calculation (`analog_midi_update_velocity`)
- When normalized travel rises past `start_pm` (default `100` permille), the key starts timing at `now_ms`.
- When travel crosses `act_pm` (default `500` permille), `dt = now_ms - start_ms` is linearly mapped between `[min_dt_ms, max_dt_ms]` (`5..120` ms) into `[max_vel, min_vel]` (`127..20`).
- Faster presses yield higher velocity; slower presses yield lower velocity.
- The key re-arms only after travel drops to or below `reset_pm` (`60` permille).

### Mod Wheel (`analog_midi_update_modwheel`)
- Travel below `mod_deadzone_pm` (`80` permille) maps to `0`.
- Travel at or above `mod_max_pm` (`950` permille) maps to `127`.
- Intermediate values scale linearly and only emit an update when the change meets `mod_hysteresis` (or reaches the `0`/`127` endpoints).

## Integration

Include the module via `DMK_MODULES` or from a keyboard module's `module.cmake`:

```cmake
include("${DMK_ROOT}/modules/analog/analog_midi/module.cmake")
```

Or on the CMake command line:

```sh
cmake -B build -DKEYBOARD=<board> -DDMK_MODULES=modules/analog/analog_midi
```

## Usage

```c
#include "analog_midi.h"

analog_midi_cfg_t cfg;
analog_midi_cfg_defaults(&cfg);

analog_midi_key_t note_key;
analog_midi_key_reset(&note_key);

analog_midi_mod_t mod_key;
analog_midi_mod_reset(&mod_key);

// In your analog scan loop (travel_pm in 0..1000, now_ms from FreeRTOS/timer):
bool triggered = false;
uint8_t vel = analog_midi_update_velocity(&note_key, &cfg, travel_pm, now_ms, &triggered);
if (triggered) {
    // Send MIDI Note-On with velocity `vel`
}

uint8_t cc_val = 0;
if (analog_midi_update_modwheel(&mod_key, &cfg, mod_travel_pm, &cc_val)) {
    // Send MIDI CC 1 (ANALOG_MIDI_CC_MODWHEEL) with value `cc_val`
}
```

## Firmware runtime

HHKB Classic also uses the optional runtime in `analog_midi_runtime.c`.
After including the module manifest, call `dmk_analog_midi_enable_runtime()`
for a target with MIDI enabled. The matrix task publishes calibrated
travel in permille after each scan. The keyboard task consumes note events
and sends continuous controls while their keys are held.

The runtime measures velocity from the peak rising travel rate before the
board's press event. It re-arms on a release movement, including Rapid
Trigger retriggers above the rest position. Opposing pitch-bend keys subtract
their travel before scaling to the signed bend range. Releasing both returns
the bend to center. Other analog CC controls include modulation (CC1),
sustain (CC64), and the momentary pedal and custom CC keycodes.
