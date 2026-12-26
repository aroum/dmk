# Rapid Trigger (`modules/analog/rapid_trigger`)

Per-key Rapid Trigger and hysteresis actuation engine (`rapid_trigger.h` / `rapid_trigger.c`) for analog (capacitive/Hall) switches.

## How It Works

- All thresholds are expressed in **permille (`0..1000`)** of the per-key calibrated signal range (`RT_FULL_SCALE = 1000`), where `0` is rest and `1000` is bottom-out (`RT_MAX_PM = 1100` clamp for over-travel).
- **Classic mode (`rt_enabled = false`)**: triggers at `act_pm` and releases at a fixed hysteresis threshold (`classic_release`).
- **Rapid Trigger mode (`rt_enabled = true`)**: arms after crossing `act_pm`, tracks the local extreme `ext`, re-triggers whenever travel rises by `press_pm` from a local minimum, and releases whenever travel drops by `release_pm` from a local maximum (respecting `bottom_dz` and `reset_pm`).
- Provides fast-path raw-threshold caching (`rt_raw_cache_t`, `rt_update_scan_cached()`, `rt_update_raw_cached()`) to avoid division in the hot scan loop.

## Integration

Include from a board's `module.cmake` or via `DMK_MODULES`:

```cmake
include("${DMK_ROOT}/modules/analog/rapid_trigger/module.cmake")
```

`module.cmake` also compiles `${DMK_ROOT}/dmk_core/features/ec_curve.c`.

## Usage

```c
#include "rapid_trigger.h"

rt_cfg_t cfg;
rt_cfg_defaults(&cfg);

rt_key_t key;
rt_key_reset(&key);
rt_key_set_range(&key, base_adc, peak_adc);

bool pressed = rt_update(&key, &cfg, raw_adc);
```
