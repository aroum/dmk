#include "config.h"
#include "hhkb_key_overrides.h"
#include "grave_escape.h"
#include "hooks.h"
#include "hold_tap.h"
#include "keys.h"
#include "layers.h"
#include "usb.h"

#ifdef HHKB_STUDIO_KEY_OVERRIDES
#include "vial.h"
#else
hhkb_key_override_t hhkb_key_overrides[HHKB_KEY_OVERRIDE_COUNT];
#endif

// The process_key hook receives the resolved usage, not a matrix position.
// Keep the chosen output until release, even if the layer or rule changes.
typedef struct {
    uint8_t input;
    uint8_t output;
} held_key_t;

static held_key_t held_keys[HHKB_KEY_OVERRIDE_COUNT];
static uint8_t active;
static uint8_t ordinary;
enum { CANCELLED = 1 }; // Below the first permitted HID output.

void hhkb_cancel_overrides(void) {
    if (!active)
        return;
    for (unsigned i = 0; i < HHKB_KEY_OVERRIDE_COUNT; ++i) {
        if (held_keys[i].output >= HID_KEY_A) {
            usb_process_key(held_keys[i].output, false);
            held_keys[i].output = CANCELLED;
        }
    }
    active = 0;
    usb_set_suppressed_modifiers(0);
}

static uint8_t resolve_output(uint8_t input) {
    uint8_t mods = usb_get_effective_modifiers();
    if (!mods || ordinary || hold_tap_has_active() || grave_escape_active())
        return 0;
    mods = (mods | (mods >> 4)) & 15;
    const uint8_t layer = layers_get_active();
    for (unsigned i = 0; i < HHKB_KEY_OVERRIDE_COUNT; ++i) {
        const hhkb_key_override_t *rule = &hhkb_key_overrides[i];
        if (rule->modifiers == mods && rule->layer == layer && rule->input == input &&
            rule->output >= HID_KEY_A && rule->output <= HID_KEY_EXSEL)
            return rule->output;
    }
    return 0;
}

// Track actual HID keys, including hold-tap repeats. A resolved layer or modifier
// hold sends no ordinary key and can therefore participate in an override.
static void track_key(uint16_t key, bool pressed) {
    if (key < HID_KEY_A || key > HID_KEY_EXSEL)
        return;
    if (pressed)
        ++ordinary;
    else if (ordinary)
        --ordinary;
}

static bool process_override(uint32_t key, bool pressed) {
    // Modified keys bypass key_sent and submit the modifier and key together.
    const bool modified = (key & 0xFF000000u) == DMK_MK;
    if (modified)
        track_key((uint8_t)key, pressed);
    if (key < HID_KEY_A || key > HID_KEY_EXSEL) {
        if (pressed && ((key >= 0xE0 && key <= 0xE7) || modified || DMK_IS_HT(key)))
            hhkb_cancel_overrides();
        return false;
    }

    if (pressed) {
        uint8_t output = resolve_output((uint8_t)key);
        if (output) {
            for (unsigned i = 0; i < HHKB_KEY_OVERRIDE_COUNT; ++i) {
                if (held_keys[i].input)
                    continue;
                held_keys[i] = (held_key_t){(uint8_t)key, output};
                ++active;
                usb_press_key_suppressed(output, 0xFF);
                return true;
            }
        }
        // Keep ordinary shortcuts intact, including when all override slots are held.
        hhkb_cancel_overrides();
        return false;
    }

    for (unsigned i = 0; i < HHKB_KEY_OVERRIDE_COUNT; ++i) {
        if (held_keys[i].input != key)
            continue;
        uint8_t output = held_keys[i].output;
        held_keys[i] = (held_key_t){0};
        if (output != CANCELLED) {
            usb_process_key(output, false);
            if (--active == 0)
                usb_set_suppressed_modifiers(0);
        }
        return true;
    }
    return false;
}

DMK_HOOK_SUBSCRIBER(hhkb_override_hooks, .process_key = process_override, .key_sent = track_key);
