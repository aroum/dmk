#include "grave_escape.h"
#include "hooks.h"
#include "keyboard.h"
#include "keys.h"
#include "oneshot.h"
#include "usb.h"
#include <stdint.h>

#ifdef DMK_GESC_SETTINGS_HEADER
#include DMK_GESC_SETTINGS_HEADER
#else
#ifndef DMK_GESC_IGNORE
#define DMK_GESC_IGNORE() 0
#define DMK_GESC_OVERRIDES() 0
#endif
#endif

#ifdef DMK_GESC_BEFORE_PRESS_HEADER
#include "config.h"
#include DMK_GESC_BEFORE_PRESS_HEADER
#endif

// Multiple bindings share one held action.
static uint16_t held;
static uint16_t selected;

bool grave_escape_active(void) { return held != 0; }

static bool grave_escape_process(uint32_t key, bool pressed) {
    if (key != DMK_GESC)
        return false;
    if (pressed) {
        if (held++ == 0) {
#ifdef DMK_GESC_BEFORE_PRESS
            DMK_GESC_BEFORE_PRESS();
#endif
            // GESC defers One-Shot consumption until its output is released.
            oneshot_send_lazy_mods();
            uint8_t mods = usb_get_effective_modifiers();
            uint8_t override_mask = DMK_GESC_OVERRIDES();
            bool force_escape = ((override_mask & 1) && (mods & (MOD_LALT | MOD_RALT))) ||
                                ((override_mask & 2) && (mods & (MOD_LCTRL | MOD_RCTRL))) ||
                                ((override_mask & 4) && (mods & (MOD_LGUI | MOD_RGUI))) ||
                                ((override_mask & 8) && (mods & (MOD_LSHIFT | MOD_RSHIFT)));
            selected = !force_escape && mods ? K_GRAV : K_ESC;
            static const uint8_t ignored_masks[] = {0, MOD_LALT | MOD_RALT, MOD_LCTRL | MOD_RCTRL, MOD_LGUI | MOD_RGUI};
            usb_press_key_suppressed(selected, ignored_masks[DMK_GESC_IGNORE()]);
        }
    } else if (held && --held == 0) {
        keyboard_send_key(selected, false);
        oneshot_on_tap_key();
        usb_set_suppressed_modifiers(0);
    }
    return true;
}

DMK_HOOK_SUBSCRIBER(grave_escape_hooks, .process_key = grave_escape_process);
