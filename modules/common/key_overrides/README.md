# Key Overrides (`modules/common/key_overrides`)

Configurable modifier + key override table (`hhkb_key_override_t`) compatible with VIA/DIA settings storage.

## How It Works

- Stores up to `HHKB_KEY_OVERRIDE_COUNT` rules, each containing `{ modifiers, layer, input, output }`.
- Subscribes to `hook_process_key` to intercept matching `(layer, modifiers, input)` combinations and emit `output` instead (suppressing overridden modifiers as needed).
- Provides `hhkb_cancel_overrides()` so other modules (such as `grave_escape`) can cleanly release active overrides before emitting a key.

## Integration

Include from a board's `module.cmake` (or via `DMK_MODULES`) and define `HHKB_KEY_OVERRIDE_COUNT`:

```cmake
target_compile_definitions(${TARGET_NAME} PRIVATE HHKB_KEY_OVERRIDE_COUNT=16)
include("${DMK_ROOT}/modules/common/key_overrides/module.cmake")
```

If using `grave_escape` alongside key overrides, also set:

```cmake
target_compile_definitions(${TARGET_NAME} PRIVATE
    DMK_GESC_BEFORE_PRESS_HEADER="hhkb_key_overrides.h"
    DMK_GESC_BEFORE_PRESS=hhkb_cancel_overrides
)
```

## Usage

Populate `hhkb_key_overrides[i]` from firmware defaults or VIA custom controls. The module automatically handles key interception via DMK hooks.
