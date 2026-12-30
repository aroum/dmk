# Layer LEDs (`modules/common/layer_leds`)

Header-only macro helper (`layer_leds.h`) for driving discrete per-layer indicator LEDs over GPIO.

## How It Works

`LAYER_LEDS_DEFINE(name, led_pins, is_active_low)` generates static helper functions specialized for a compile-time array of GPIO pins:
- `<name>_init()` — initializes all pins as outputs and selects layer `0`.
- `<name>_select(uint8_t layer)` — lights the LED corresponding to `layer` and turns off all others.
- `<name>_set_blanked(bool blanked)` — blanks or restores the LEDs without losing the active layer index (useful for sleep/suspend).

## Integration

Include from a board's `module.cmake` or via `DMK_MODULES`:

```cmake
include("${DMK_ROOT}/modules/common/layer_leds/module.cmake")
```

Requires `hal_gpio.h` from the target platform.

## Usage

```c
#include "layer_leds.h"

static const uint8_t my_leds[] = { 12, 13, 14 };
LAYER_LEDS_DEFINE(board_leds, my_leds, true); // active-low LEDs

// In hook_early_init():
board_leds_init();

// In hook_layer_change(uint8_t layer):
board_leds_select(layer);
```
