# Grave Escape (`modules/common/grave_escape`)

QMK-compatible `QK_GRAVE_ESCAPE` (`DMK_GESC = 0x7c16`) handler for DMK.

## How It Works

- Intercepts `DMK_GESC` key events via `hook_process_key`.
- When pressed without Shift or GUI modifiers, sends `KC_ESC`.
- When pressed with Shift or GUI (or configured ignored modifiers), sends `KC_GRV` (`~` / `` ` ``).
- Supports an optional `DMK_GESC_BEFORE_PRESS` hook (configured via `DMK_GESC_BEFORE_PRESS_HEADER`) to cancel active key overrides before sending the output key.
- Tracks active state with `grave_escape_active()`.

## Integration

Enable via `DMK_MODULES` or include from a board's `module.cmake`:

```cmake
include("${DMK_ROOT}/modules/common/grave_escape/module.cmake")
```

Or on the CMake command line:

```sh
cmake -B build -DKEYBOARD=<board> -DDMK_MODULES=modules/common/grave_escape
```

## Usage

Assign `QK_GESC` (`0x7c16`) in your keymap or VIA/Vial layout. No extra initialization calls are required; the module registers itself via `DMK_HOOK_SUBSCRIBER`.
