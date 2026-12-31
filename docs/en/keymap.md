**Language / Язык:** [English](keymap.md) | [Русский](../ru/keymap.md)

**Documentation / Документация:** [Build](build.md) • [Config](config.md) • [Keycodes](keycodes.md) • [Keymap](keymap.md) • [Pins](pins.md) • [VIA/DIA/Vial](vial.md) • [DIA](dia.md) • [Modules](modules.md) • [MIDI](midi.md) • [Wizard](https://aroum.github.io/dmk/wizard/)

---

# Keymap and Behaviors Guide

## Logical Keymaps and Layers

To avoid duplicate variable allocation across multiple compilation units, keymaps, macros, and layer sizes are defined within a `#ifdef DEFINE_KEYMAP` block inside `config.h`. The core framework defines `DEFINE_KEYMAP` prior to including `config.h` inside `dmk_core/features/layers.c` to instantiate the variables.

### Inlining Keymaps

Keymaps are defined directly as a 3D array: `const uint32_t keymap[][NUM_ROWS][NUM_COLS]`.

```c
#ifdef DEFINE_KEYMAP
#define DEF 0
#define FN1 1

const uint32_t keymap[][NUM_ROWS][NUM_COLS] = {
    [DEF] = {
       { K_Q,    K_W,    K_E,    K_R,    K_T,         K_Y,    K_U,    K_I,    K_O,   K_P },
       { K_A,    K_S,    K_D,    K_F,    K_G,         K_H,    K_J,    K_K,    K_L,   K_ENT },
       { K_Z,    K_X,    K_C,    K_V,    K_B,         K_N,    K_M,    K_ALT,  K_CTRL,K_SHFT },
       { K_NO,   K_NO,   K_NO,   K_BSPC, FN1,         K_SPC,  K_TRNS, K_NO,  K_NO,  K_NO }
    },
    [FN1] = {
       { K_ESC,  K_APOS, K_A_U,  K_BRAL, K_BRAR,      K_7,    K_8,    K_9,    K_MIN, K_SLSH },
       { K_TAB,  K_A_L,  K_A_D,  K_A_R,  K_HASH,      K_4,    K_5,    K_6,    K_EQU, K_ENT },
       { K_SHFT, K_BKSL, K_SCLN, K_COMM, K_DOT,       K_1,    K_2,    K_3,    K_ALT, K_SHFT },
       { K_NO,   K_NO,   K_NO,   K_BSPC, K_TRNS,      K_0,    K_TRNS, K_NO,  K_NO,  K_NO }
    }
};

const size_t keymap_layers = sizeof(keymap) / sizeof(keymap[0]);
#endif
```

> [!NOTE]
> For simple layer switching without modifiers, you can use the `L_0` to `L_15` keycodes directly (e.g. `L_1` to momentarily switch to layer 1). These are a lighter alternative to the `MO(layer)` macro and process instantly in the matrix loop.
>
> See [keycodes.md](keycodes.md) for a list of all keycodes.

### Optional External Keymap

If you want to keep keymaps in a separate file, the framework supports a hook to include `keymap_external.h` if it is present in the keyboard's directory:

```c
#ifdef DEFINE_KEYMAP
#if __has_include("keymap_external.h")
    #include "keymap_external.h"
#else
    // Inline keymap definitions...
#endif
#endif
```

---

## Macros

The firmware implements a macro execution engine that allows simulating sequences of key presses and releases with delays (in milliseconds).

### Defining Macro Steps

Each macro step (macro action) is described by the `MacroStep` structure and consists of an action type (`MacroAction`) and an associated value (keycode or delay time in ms):

- **`KEY_DOWN`** (or the helper macro `M_DN(key)`) — press and hold a key.
- **`KEY_UP`** (or the helper macro `M_UP(key)`) — release a key.
- **`DELAY`** (or the helper macro `M_D(ms)`) — delay execution of the next step in milliseconds.

#### Example of macro step declaration:

```c
#include "keys.h"

// Macro to emulate Alt + Tab sequence
const MacroStep MACRO_ALT_TAB[] = {
    M_DN(K_ALT),   // Hold Alt
    M_D(200),      // Wait 200 ms
    M_DN(K_TAB),   // Hold Tab
    M_D(200),      // Wait 200 ms
    M_UP(K_TAB),   // Release Tab
    M_UP(K_ALT)    // Release Alt
};
```

### Registering Macros in config.h

For the firmware to recognize your macros, they must be registered in the global `keyboard_macros` array in your keyboard's [`config.h`](config.md) file.

```c
// 1. Declare macro steps arrays
const MacroStep MACRO_ALT_TAB[] = {
    M_DN(K_ALT), M_D(200), M_DN(K_TAB), M_D(200), M_UP(K_TAB), M_UP(K_ALT)
};

const MacroStep MACRO_HELLO[] = {
    M_DN(K_H), M_UP(K_H),
    M_DN(K_E), M_UP(K_E),
    M_DN(K_L), M_UP(K_L),
    M_DN(K_L), M_UP(K_L),
    M_DN(K_O), M_UP(K_O)
};

// 2. Register them in keyboard_macros array
const Macro keyboard_macros[] = {
    [0] = { MACRO_ALT_TAB, sizeof(MACRO_ALT_TAB) / sizeof(MACRO_ALT_TAB[0]) },
    [1] = { MACRO_HELLO, sizeof(MACRO_HELLO) / sizeof(MACRO_HELLO[0]) }
};

// 3. Define total macro count
const uint8_t keyboard_macros_count = sizeof(keyboard_macros) / sizeof(keyboard_macros[0]);
```

### Using Macros in the Keymap

To bind a macro to a specific key, use the `M(index)` macro, where `index` is the sequential index of the macro in the `keyboard_macros` array (starting from `0`):

```c
const uint32_t keymap[][NUM_ROWS][NUM_COLS] = {
    [0] = {
        { K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, M(0) }, // M(0) runs Alt+Tab
        { K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K, K_L, M(1) }, // M(1) types "hello"
        ...
    }
};
```

> [!TIP]
> **Language layout switching via macros and layers:**
> You can use a macro to set up a dedicated layout for another OS language. The macro sends an OS language shortcut (e.g., `Shift + Alt` or `Win + Space`) while simultaneously toggling a firmware layer (e.g., via `TG(1)` or `MO(1)`):
>
> ```c
> // Macro: Toggle OS language (Shift + Alt) and activate Layer 1
> const MacroStep MACRO_SWITCH_LANG_RU[] = {
>     M_DN(K_LSFT),
>     M_DN(K_LALT),
>     M_UP(K_LALT),
>     M_UP(K_LSFT),
>     M_DN(TG(1)), // Toggle Layer 1
>     M_UP(TG(1))
> };
> ```
>
> This enables separate layers customized for specific OS language keymaps while keeping the OS and firmware layer state synchronized.

## Chords

```c
// Pack three coordinates into a single byte (8 bits)
typedef struct {
    uint8_t row   : 2; // 2 bits for rows (0..3)
    uint8_t col   : 4; // 4 bits for columns (0..15)
    uint8_t layer : 2; // 2 bits for layers (0..3)
} PackedKey;
```

```c
#include <stdint.h>
#include <stdbool.h>

// Structure for a physical key on a specific layer
typedef struct {
    uint8_t row;
    uint8_t col;
    uint8_t layer;
} KeyCoord;

// Maximum number of keys held simultaneously in a single chord
#define MAX_CHORD_KEYS 4 

// Chord structure
typedef struct {
    KeyCoord keys[MAX_CHORD_KEYS]; // Array of keys composing the chord
    uint8_t key_count;             // Actual number of keys in this chord
    void (*action)(void);          // Pointer to the function executed on trigger
} Chord;

// Macro to create a key coordinate: K(Row, Col, Layer)
#define K(r, c, l) {r, c, l}

// Action functions triggered on chord activation
void do_copy(void) { /* Code for Ctrl+C */ }
void do_paste(void) { /* Code for Ctrl+V */ }

// List of all chords in the firmware
const Chord my_chords[] = {
    // Chord 1: Keys (0,1) and (0,2) held on layer 0 -> triggers do_copy
    {  
        .keys = { K(0,1,0), K(0,2,0) }, 
        .key_count = 2, 
        .action = do_copy 
    },
    
    // Chord 2: Three keys on layer 1
    {  
        .keys = { K(1,1,1), K(1,2,1), K(2,0,1) }, 
        .key_count = 3, 
        .action = do_paste 
    },
};

#define CHORDS_COUNT (sizeof(my_chords) / sizeof(my_chords[0]))
```

### Runtime combos in DIA

New DMK combos use matrix positions on a specific active layer. Changing a keycode at a trigger position leaves the combo intact. Existing keycode combos retain their behavior. To convert one, select **Use matrix positions**, then pick its trigger keys again. DIA hides **Combos** if the device reports no slots or does not support the combo commands.

Standard VIA has no combo command. DIA uses Vial Dynamic Entry (`FE 0D`, operations `03` and `04`) whether DMK negotiates as VIA or Vial. The DMK extension uses ASCII `DMKC` at request bytes 14–17. Byte 18 on writes encodes the layer scope in bits 0–6 (0 = all layers; otherwise layer + 1) and the trigger type in bit 7 (0 = keycodes, 1 = matrix). A matrix combo requires a specific layer. Its four 16-bit little-endian input fields encode `((row << 8) | column) + 1`; zero means unused. The output field is still a keycode.

Set request byte 19 to `0x80` to declare matrix support. A tagged reply returns the stored flags at byte 11, `DMKC` at bytes 12–15 and `0x80` at byte 16 when the firmware supports matrix triggers. Clients without matrix support see matrix slots as empty, and writes to those slots are rejected. Untagged writes to ordinary keycode slots remain global.


## Modifiers and Layers (Mod/Layer)

Supports up to 16 layers.

### Momentary activates layer/mod

- FN1/LSHIFT > Momentarily activates a layer or modifier. As soon as you let go of the key, the layer is deactivated.
- `L_0` ... `L_15` > Raw Layer Momentary Switch. Instantly toggles the specific layer bit (e.g. `L_1` for Layer 1) while held. This is a lighter alternative to `MO(layer)` and maps directly to layer indexes.

```c
// --------------------------------------------------------------------------
// PURE LAYERS AND OTHER MODES
// --------------------------------------------------------------------------

// Layer identifiers
enum layers {
    BASE_LAYER = 0, 
    FN1,            
    NUM_LAYER       
};

// ==========================================================================
// 3. KEYMAP WITH UPDATED MO 
// ==========================================================================

const uint32_t keymap[][NUM_ROWS][NUM_COLS] = {
    // LAYER 0: Base layout
    [BASE_LAYER] = {
        // MO(FN1) -> Activates layer 1 while the key is held (Momentary).
        { MO(FN1), K_A, K_B, K_C }
    }
};
```

### Modified key

```c
// --------------------------------------------------------------------------
// MACROS FOR MODIFIED KEYS (MK)
// Allow packaging modifiers and a keycode into a single bind.
// --------------------------------------------------------------------------

// Packaging: High byte — modifier mask, Low byte — keycode
#define MK(mod_mask, kc) (DMK_MK | ((mod_mask) << 8) | (kc))

// Custom binds:
// MK_S_A     -> Pressing sends Shift + A
// MK_SA_A    -> Pressing sends Shift + Alt + A
#define MK_S_A    MK(MOD_LSHIFT, K_A)
#define MK_SA_A   MK(MOD_LSHIFT | MOD_LALT, K_A)
```

### Sticky Keys (ONE SHOT)

See [ZMK Sticky Key Documentation](https://zmk.dev/docs/keymaps/behaviors/sticky-key) for concept details.

- OS > Momentarily activates a layer or modifier until the next key is pressed.

```c
// ==========================================================================
// 1. CONFIGURATION PARAMETERS 
// ==========================================================================
// Timeout (in ms). If no key is pressed within 1.5s after tapping 
// an OS key, the modifier is automatically released.
#define ONESHOT_TIMEOUT 1500

// 1 - Enabled: Modifier is deactivated as soon as the next key is PRESSED.
//             Prevents accidental double capitalization on fast typing.
// 0 - Disabled: Modifier remains active until the next key is RELEASED.
#define ONESHOT_QUICK_RELEASE 1

// [lazy]
// 1 - Enabled: Keyboard does NOT send the modifier to the host immediately on tap.
//             It is sent to the OS only BEFORE the next regular key is pressed.
//             Prevents launching the Windows Start menu on accidental OS_GUI tap.
// 0 - Disabled: Modifier is sent to the host immediately upon tapping the OS key.
#define ONESHOT_LAZY 1

// Note: Callum-style combining is natively active by default. If one OS mod is tapped 
//       while another is active, they stack together (e.g. OS_SHIFT + OS_CTRL).
#define ONESHOT_COMBINE_MODIFIERS 1

// Additional mode: double tapping the OS key locks it permanently active 
// (until the third tap). [Not implemented yet]
#define ONESHOT_TAP_TOGGLE 0

// Note: Natively active by default. Holding the key longer than TAPPING_TERM
//       turns it temporarily into a regular held modifier/layer which deactivates on release.
#define ONESHOT_HOLD_TRIGGER 1
// ==========================================================================
// 2. BINDS AND MACROS FOR KEYMAPS (Utilities)
// ==========================================================================

// System modifier masks
#define MOD_LCTRL  (1 << 0)
#define MOD_LSHIFT (1 << 1)
#define MOD_LALT   (1 << 2)
#define MOD_LGUI   (1 << 3)

// Mask for Hyper Key (equivalent to &sk LG(LS(LA(LCTRL))) in ZMK)
#define MOD_HYPER (MOD_LCTRL | MOD_LSHIFT | MOD_LALT | MOD_LGUI)

// One-Shot (OS) universal macro.
// `OS(MOD_...)` recognizes modifier spelling; numeric values < 32 select a layer.
// Prefer explicit `OS_MOD(mask)` and `OS_LAYER(layer)` in new configs.
#define OS(val) ...

// Quick shortcuts for OSM (One Shot Modifiers)
#define OS_SHIFT   OS(MOD_LSHIFT)
#define OS_CTRL    OS(MOD_LCTRL)
#define OS_ALT     OS(MOD_LALT)
#define OS_GUI     OS(MOD_LGUI)
#define OS_HYPER   OS(MOD_HYPER) // The Hyper Key shortcut


// ==========================================================================
// 3. KEYMAP USAGE EXAMPLE
// ==========================================================================


// Two-layer keyboard matrix
const uint32_t keymap[][NUM_ROWS][NUM_COLS] = {
    
    // LAYER 0: Base layout
    [BASE_LAYER] = {
        { K_Q,     K_W,     K_E,    K_R,    K_T,
        
        // OS(NUM_LAYER)   -> Tapped and released: next keypress will be a number,
        //                        after which the keyboard automatically returns to BASE_LAYER.
        // OS_HYPER            -> Tapped and released: activates Ctrl+Shift+Alt+Cmd
        //                        for the next keypress (OS shortcut launcher).
        OS(NUM_LAYER), OS_HYPER, K_S, K_D, K_SPC }
    },

    // LAYER 1: Numbers
    [NUM_LAYER] = {
        { K_1,    K_2,    K_3,    K_TRNS, K_TRNS,
        
        // OS_SHIFT            -> Tapped and released: temporarily enables Shift.
        //                        Useful for typing a symbol on the number layer.
        OS_SHIFT, K_TRNS, K_TRNS, K_TRNS, K_TRNS }
    }
};
```

### Hold-Tap

`HT(hold, tap)` resolves two explicit actions. Either side can be a normal HID key, a modifier or `MO`/`TG` layer action. Legacy `HT(1, key)` / `HT(FN1, key)` remain supported; explicit `HT(MO(FN1), K_A)` is recommended in new configs. Use `KEY(value)` for a numeric/custom HID alias. See [Universal Hold-Tap](keycodes.md#universal-hold-tap) for examples and VIA limitations.

```c
// Duration (in ms) to hold the key to recognize it as "Hold" 
// (activation of layer or modifier).
#define TAPPING_TERM_DEFAULT 200

// Priority modes for Hold-Tap:
// - Default (no flags defined): Tap-Preferred. If pressed and released within
//   TAPPING_TERM, sends keycode (kc) even if another key is pressed.
//   This prevents accidental modifier triggers during fast typing / rolling.
// - HOLD_TAP_TAP_PREFERRED 1: Explicitly enforces Tap-Preferred mode.
// - PERMISSIVE_HOLD 1: Enables Permissive Hold. Pressing another key while
//   the HT key is held immediately resolves the HT key to "Hold" without
//   waiting for the 200ms timeout (useful for faster shortcut execution).
//   (Note: ensure HOLD_TAP_TAP_PREFERRED is set to 0 when enabling PERMISSIVE_HOLD).
#define PERMISSIVE_HOLD 0
#define HOLD_TAP_TAP_PREFERRED 1

// Quick Tap (Auto-repeat tap):
// Interval (in ms) within which pressing the same Hold-Tap key again will
// immediately hold down the tap keycode (triggering OS key repeat).
// - To disable: set #define QUICK_TAP_TERM 0 or remove it from config (default is 0 / disabled).
// - To enable: set desired window (e.g. 120-150 ms).
#define QUICK_TAP_TERM 0

// HT and HT_T are provided by keys.h; do not redefine their encoding.
// HT(K_A, K_B): hold A, tap B.
// HT(MO(FN1), K_A): hold layer FN1, tap A.
// HT(K_A, TG(FN1)): hold A, toggle FN1 on tap.
// HT_T(K_LCTL, K_SPC, 200): custom timeout, 1..255 ms (0 = global).

// ==========================================================================
// 3. KEYMAP USAGE EXAMPLE
// ==========================================================================

enum layers {
    BASE_LAYER = 0, 
    FN1             // Layer 1 (fits in 0-15 range)
};


const uint32_t keymap[][NUM_ROWS][NUM_COLS] = {
    
    [BASE_LAYER] = {
        // 1. LAYER-TAP EQUIVALENT (&lt 1 A)
        // Held: activates layer 1 (FN1). Tapped: sends regular key 'A'.
        { HT(MO(FN1), K_A),

        // 2. MOD-TAP EQUIVALENT (&mt LSHIFT F)
        // Held: is Left Shift. Tapped: sends key 'F'.
        // The hold argument is an ordinary HID modifier key.
        HT(K_LSFT, K_F),

        // 3. CUSTOM HOLD-TAP WITH INDIVIDUAL TIMEOUT
        // For this key (Space / Ctrl), the per-key timeout is 200ms (1..255).
        HT_T(K_LCTL, K_SPC, 200) }
    }
};
```

### Toggle

- TG > Layer Toggle, activating it if it's inactive and vice versa.

```c
#define TG(layer)    (DMK_TG | (layer))

// ==========================================================================
// 3. KEYMAP USAGE EXAMPLE
// ==========================================================================

enum layers {
    BASE_LAYER = 0, 
    FN1             // Layer 1
};


const uint32_t keymap[][NUM_ROWS][NUM_COLS] = {
    
    [BASE_LAYER] = {
        { TG(FN1) }
    }
};
```

### Consumer Media Keys

To use Consumer Page media keys in your keymap (e.g., `K_MUTE`, `K_VOLU`, `K_VOLD`, `K_PLAY`, etc.), you must enable `EXTRAKEY_ENABLE` in your keyboard's config.h. See [config.md](config.md) and [keycodes.md](keycodes.md) for details.

---

## Encoders Configuration

If your keyboard features rotary encoders, you can configure their pins, resolution, and actions for each rotation direction. Encoders support keyboard layers: when switching the keyboard layer, the encoder actions automatically switch to the corresponding layer.

If encoder pins are not defined in `config.h`, the encoder support code is automatically excluded from the build.

### Pin Assignment

To configure encoders, specify arrays of pins `A` and `B` in the `config.h` file. The number of pins in both arrays must match:

```c
#define ENCODER_PINS_A  { GPIO9, GPIO10 }
#define ENCODER_PINS_B  { GPIO11, GPIO12 }
```

### Resolution

Resolution specifies the number of quadrature state changes (steps) required to dispatch a single keypress event. By default, the resolution is `4`. You can configure it as follows:

```c
// Set a fixed resolution for all encoders:
#define ENCODER_RESOLUTION 2

// Or individually for each encoder:
#define ENCODER_RESOLUTIONS { 2, 4 }

// Alternatively, specify detent and pulse counts to calculate resolution automatically (detents / pulses):
#define ENCODER_DETENTS { 30, 24 }
#define ENCODER_PULSES  { 15, 24 }
```

### Encoder Keymap

The keymap mapping for encoders is defined as a 3D array inside the `DEFINE_KEYMAP` block in `config.h`. The array must have the same number of layers as the primary keyboard `keymap`:

```c
#ifdef DEFINE_KEYMAP
#define DEF 0
#define FN1 1

const uint32_t encoder_keymap[][NUM_ENCODERS][2] = {
    [DEF] = {
        { K_VOLU, K_VOLD }, // Encoder 1: clockwise (CW), counter-clockwise (CCW)
        { K_LEFT, K_RIGHT } // Encoder 2: CW, CCW
    },
    [FN1] = {
        { K_MNXT, K_MPRV }, // Encoder 1 on FN1 layer
        { K_TRNS, K_TRNS }  // Encoder 2 (transparent fall-through)
    }
};
#endif
```
