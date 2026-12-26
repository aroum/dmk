# Deep Repeat (`modules/analog/deep_repeat`)

Analog-depth key repeat module for directional, paging, and editing keys. Pressing a supported key past a configurable analog depth threshold triggers fast, independent key repeats without relying on host OS key repeat.

## How It Works

- Tracks per-key normalized analog depth in `hhkb_repeat_depth[MATRIX_ROWS][MATRIX_COLS]` (packed with `HHKB_REPEAT_DEPTH_SHIFT` / `HHKB_REPEAT_DEPTH_MASK`).
- When a pressed key belongs to one of the enabled categories (arrows, pages, or editing keys) and its depth crosses the configured threshold (with `HHKB_REPEAT_HYSTERESIS`), `hhkb_repeat_tick()` schedules and emits repeat reports after the initial `FIRST_REPEAT_DELAY_MS`.
- Exposes VIA/DIA control IDs `HHKB_REPEAT_VIA_FIRST`..`HHKB_REPEAT_VIA_LAST` (`73..78`) and compact config save/load (`hhkb_repeat_save()` / `hhkb_repeat_load()`).

## Integration

Include from a board's `module.cmake`:

```cmake
include("${DMK_ROOT}/modules/analog/deep_repeat/module.cmake")
```

The board must provide `ec_settings.h` and `HHKB_DEEP_REPEAT` configuration.

## Usage

```c
#include "deep_repeat.h"

// Handle VIA control messages:
hhkb_repeat_via(op, id, value, reply);

// Notify on key state changes:
hhkb_repeat_key(row, col, keycode, pressed);

// Poll from matrix/USB task to get next wake tick:
TickType_t next_wait = hhkb_repeat_tick(xTaskGetTickCount());
```
