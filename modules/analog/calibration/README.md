# Analog Calibration Request (`modules/analog/calibration`)

Header-only cross-task calibration request helper (`cal_request.h`) for analog keyboards.

## How It Works

Non-matrix tasks (such as VIA/HID command handlers) post calibration requests into a shared `volatile uint8_t` slot using `cal_request_post()`. The matrix scan task consumes the pending request at a safe scan boundary via `cal_request_take()`, ensuring calibration state is never mutated mid-scan.

Supported requests (`cal_request_t`):
- `CAL_REQ_NONE`
- `CAL_REQ_START`
- `CAL_REQ_FINISH`
- `CAL_REQ_ENABLE`
- `CAL_REQ_DISABLE`

A newer request in the same slot overwrites any unconsumed request (last wins).

## Integration

Include from a board's `module.cmake`:

```cmake
include("${DMK_ROOT}/modules/analog/calibration/module.cmake")
```

Or pass `-DDMK_MODULES=modules/analog/calibration`.

## Usage

Define `CAL_REQ_ENTER()` and `CAL_REQ_EXIT()` critical-section macros before including `cal_request.h`:

```c
#define CAL_REQ_ENTER() taskENTER_CRITICAL()
#define CAL_REQ_EXIT()  taskEXIT_CRITICAL()
#include "cal_request.h"

static volatile uint8_t cal_slot = CAL_REQ_NONE;

// From VIA/UI task:
cal_request_post(&cal_slot, CAL_REQ_START);

// From matrix task at scan boundary:
cal_request_t req = cal_request_take(&cal_slot);
```
