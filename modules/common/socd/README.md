# SOCD Cleaner (`modules/common/socd`)

Simultaneous Opposing Cardinal Directions (SOCD) resolver for `W`/`S` and `A`/`D`.

## How It Works

- Intercepts `K_W`, `K_A`, `K_S`, and `K_D` key events via `socd_process_key()`.
- Supports multiple resolution modes (last-input priority, first-input priority, neutral/cancel, and per-axis `W/S` and `A/D` priority) plus an optional switch delay (`0..31`, `SOCD_DELAY_MAX`) checked via `socd_check_timeouts()`.
- Stores configuration in `socd_config` and exposes VIA/DIA control handlers starting at `SOCD_VIA_FIRST` (`68`) via `socd_via()`.

## Integration

Enable via `DMK_MODULES` or include from a board's `module.cmake`:

```cmake
include("${DMK_ROOT}/modules/common/socd/module.cmake")
```

Or on the CMake command line:

```sh
cmake -B build -DKEYBOARD=<board> -DDMK_MODULES=modules/common/socd
```

## Usage

```c
#include "socd.h"

// Handle VIA control messages (id >= SOCD_VIA_FIRST):
socd_via(op, id, value, reply);

// Poll switch-delay timeouts from the main/USB loop:
TickType_t next_wait = socd_check_timeouts(xTaskGetTickCount());
```
