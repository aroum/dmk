// FreeRTOS includes
#include "FreeRTOS.h"
#include "queue.h"
#include "task.h"
#include <stdbool.h>

// HAL includes
#include "app_usb_hid.h"

// General C includes
#include "stdio.h"

// Project includes
#include "config.h"
#include "hooks.h"
#include "key_overrides.h"
#include "keys.h"
#include "task_internal.h"
#include "usb.h"

// Standard 6KRO USB HID keyboard report size
#define KEY_REPORT_SIZE 6

// Active keyboard report cache sent to host on change
static USB_HID_KeyboardReport_TypeDef current_report;
static uint8_t s_real_mods = 0;
static uint8_t s_weak_mods = 0;
#ifdef DMK_KEY_OVERRIDE_COUNT
dmk_key_override_t key_overrides[DMK_KEY_OVERRIDE_COUNT];
static uint8_t s_active_overrides;

uint32_t usb_resolve_override(uint32_t key, uint8_t layer) {
    uint8_t mods = usb_get_effective_modifiers();
    if (!mods || key < HID_KEY_A || key > HID_KEY_EXSEL)
        return key;
    mods = (mods | (mods >> 4)) & 15;
    for (unsigned i = 0; i < DMK_KEY_OVERRIDE_COUNT; ++i) {
        const dmk_key_override_t *rule = &key_overrides[i];
        if (rule->modifiers != mods || rule->layer != layer || rule->input != key || !rule->output)
            continue;
        // An ordinary shortcut already in progress keeps its modifiers.
        if (!s_active_overrides)
            for (unsigned slot = 0; slot < KEY_REPORT_SIZE; ++slot)
                if (current_report.Keycodes[slot])
                    return key;
        return DMK_KEY_OVERRIDE | rule->output;
    }
    return key;
}
#endif
#ifdef HHKB_GRAVE_ESCAPE
static uint8_t s_suppressed_mods;
#endif
// Only reported 6KRO slots need ownership counts.
static uint8_t s_key_refs[KEY_REPORT_SIZE];

static uint8_t s_real_refs[8], s_weak_refs[8];
static void update_mods(uint8_t *state, uint8_t refs[8], uint8_t mask, bool pressed) {
    for (unsigned i = 0; i < 8; ++i)
        if (mask & (1U << i)) {
            if (pressed) {
                if (refs[i] != UINT8_MAX)
                    ++refs[i];
            } else if (refs[i])
                --refs[i];
            if (refs[i])
                *state |= 1U << i;
            else
                *state &= ~(1U << i);
        }
}

uint8_t usb_get_effective_modifiers(void) {
    return s_real_mods | s_weak_mods;
}

#ifdef MATRIX_REPORT_BATCH
static bool add_key_to_report(uint8_t keycode);
static bool del_key_from_report(uint8_t keycode);
static uint32_t s_batched_usages[8];
static bool s_batch_pending;

void usb_flush_batched_keys(void) {
    if (!s_batch_pending)
        return;
    s_batch_pending = false;
    for (unsigned i = 0; i < 8; ++i)
        s_batched_usages[i] = 0;
    USB_HID_SendReport(&current_report);
}

void usb_process_batched_key(uint16_t keycode, bool pressed) {
#ifdef DMK_KEY_OVERRIDE_COUNT
    if (s_active_overrides && pressed) {
        usb_process_key(keycode, true);
        return;
    }
#endif
    // Keep modifier ordering and non-keyboard reports on the immediate path.
    if (keycode == 0 || keycode >= 0xe0) {
        usb_process_key(keycode, pressed);
        return;
    }
    uint32_t *seen = &s_batched_usages[keycode / 32];
    uint32_t bit = UINT32_C(1) << (keycode % 32);
    if (*seen & bit)
        usb_flush_batched_keys();
    bool changed = pressed ? add_key_to_report((uint8_t)keycode) : del_key_from_report((uint8_t)keycode);
    if (changed) {
        *seen |= bit;
        s_batch_pending = true;
    }
}
#endif

static bool sync_report_modifiers(void) {
    uint8_t combined = s_real_mods | s_weak_mods;
#ifdef DMK_KEY_OVERRIDE_COUNT
    if (s_active_overrides)
        combined = 0;
#endif
#ifdef HHKB_GRAVE_ESCAPE
    combined &= ~s_suppressed_mods;
#endif
    if (current_report.Modifier != combined) {
        current_report.Modifier = combined;
        return true;
    }
    return false;
}

#ifdef HHKB_GRAVE_ESCAPE
// Suppression changes reports, never the physical/One-Shot ownership counters.
void usb_press_key_suppressed(uint8_t keycode, uint8_t mask) {
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    s_suppressed_mods = mask;
    usb_process_key(keycode, true);
}
void usb_set_suppressed_modifiers(uint8_t mask) {
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    s_suppressed_mods = mask;
    if (sync_report_modifiers())
        USB_HID_SendReport(&current_report);
}
#endif

static bool add_key_to_report(uint8_t keycode) {
    int empty_idx = -1;
    for (int i = 0; i < KEY_REPORT_SIZE; i++) {
        if (current_report.Keycodes[i] == keycode) {
            if (s_key_refs[i] != UINT8_MAX)
                ++s_key_refs[i];
            return false;
        }
        if (empty_idx < 0 && current_report.Keycodes[i] == 0) {
            empty_idx = i;
        }
    }
    if (empty_idx >= 0) {
        current_report.Keycodes[empty_idx] = keycode;
        s_key_refs[empty_idx] = 1;
        return true;
    }
    return false;
}

static bool del_key_from_report(uint8_t keycode) {
    for (int i = 0; i < KEY_REPORT_SIZE; i++) {
        if (current_report.Keycodes[i] == keycode) {
            if (s_key_refs[i] > 1) {
                --s_key_refs[i];
                return false;
            }
            s_key_refs[i] = 0;
            current_report.Keycodes[i] = 0;
            return true;
        }
    }
    return false;
}

#ifdef HHKB_DEEP_REPEAT
void usb_repeat_keys(const uint8_t *keys, unsigned count) {
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    USB_HID_KeyboardReport_TypeDef released = current_report;
    bool changed = false;
    for (unsigned slot = 0; slot < KEY_REPORT_SIZE; ++slot) {
        // A duplicate mapping also owns this usage. Keep it held for that owner.
        if (s_key_refs[slot] != 1)
            continue;
        for (unsigned i = 0; i < count; ++i) {
            if (released.Keycodes[slot] == keys[i]) {
                released.Keycodes[slot] = 0;
                changed = true;
                break;
            }
        }
    }
    if (changed)
        USB_HID_SendRepeat(&released, &current_report);
}
#endif

#ifdef DMK_KEY_OVERRIDE_COUNT
static bool cancel_overrides(bool pressed) {
    if (!pressed || !s_active_overrides)
        return false;
    // While overrides own the report no ordinary key can share its slots.
    keyboard_cancel_overrides();
    for (unsigned i = 0; i < KEY_REPORT_SIZE; ++i) {
        current_report.Keycodes[i] = 0;
        s_key_refs[i] = 0;
    }
    s_active_overrides = 0;
    return true;
}
#endif

/**
 * @brief Initialize USB HID stack and clear initial keyboard report buffers.
 */
void usb_init(void) {
    USB_HID_Init();

    for (unsigned i = 0; i < 8; ++i)
        s_real_refs[i] = s_weak_refs[i] = 0;
    s_real_mods = 0;
    s_weak_mods = 0;
#ifdef DMK_KEY_OVERRIDE_COUNT
    s_active_overrides = 0;
#endif
#ifdef HHKB_GRAVE_ESCAPE
    s_suppressed_mods = 0;
#endif
    current_report.ReportID = 1;
    current_report.Modifier = 0;
    current_report.Reserved = 0;
    for (int i = 0; i < KEY_REPORT_SIZE; i++) {
        current_report.Keycodes[i] = 0;
        s_key_refs[i] = 0;
    }
}

/**
 * @brief Zero-Queue Fast Path: processes a key event, updates the active HID report, and transmits to host.
 * @param keycode 16-bit USB HID / Consumer keycode.
 * @param pressed True for press, false for release.
 */
void usb_process_key(uint16_t keycode, bool pressed) {
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    // Handle Consumer / Media keys (Volume, Play/Pause, Brightness, etc.)
    if (keycode & KEY_CONSUMER_FLAG) {
        uint16_t usage = keycode & ~KEY_CONSUMER_FLAG;
        USB_HID_SendConsumerReport(pressed ? usage : 0);
        return;
    }

    bool report_changed = false;
#ifdef DMK_KEY_OVERRIDE_COUNT
    report_changed = cancel_overrides(pressed && keycode);
#endif

    if (keycode >= 0xE0 && keycode <= 0xE7) {
        uint8_t mod_bit = (uint8_t)(1U << (keycode - 0xE0));
        update_mods(&s_real_mods, s_real_refs, mod_bit, pressed);
        report_changed |= sync_report_modifiers();
    } else if (keycode != 0) {
        report_changed |= pressed ? add_key_to_report((uint8_t)keycode) : del_key_from_report((uint8_t)keycode);
    }

#if defined(HHKB_GRAVE_ESCAPE) || defined(DMK_KEY_OVERRIDE_COUNT)
    // Commit a newly selected suppression mask together with the key itself.
    report_changed |= sync_report_modifiers();
#endif
    // Only send over USB if report payload changed (saves bus bandwidth)
    if (report_changed) {
        USB_HID_SendReport(&current_report);
    }
}

#ifdef DMK_KEY_OVERRIDE_COUNT
void usb_process_override(uint8_t output, bool pressed) {
    if (!output || (!pressed && !s_active_overrides))
        return;
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    s_active_overrides += pressed ? 1 : -1;
    bool changed = pressed ? add_key_to_report(output) : del_key_from_report(output);
    if (sync_report_modifiers() || changed)
        USB_HID_SendReport(&current_report);
}
#endif

/**
 * @brief Batch process modifier keys: atomically update modifier bitmask and transmit to host.
 */
void usb_process_modifiers(uint8_t mod_mask, bool pressed) {
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    if (mod_mask == 0) {
        return;
    }
    update_mods(&s_real_mods, s_real_refs, mod_mask, pressed);
    bool changed = false;
#ifdef DMK_KEY_OVERRIDE_COUNT
    changed = cancel_overrides(pressed);
#endif
    if (sync_report_modifiers() || changed) {
        USB_HID_SendReport(&current_report);
    }
}

/**
 * @brief Batch process modified key: atomically update modifiers and keycode in a single HID report.
 */
void usb_process_key_with_modifiers(uint8_t mod_mask, uint8_t keycode, bool pressed) {
#ifdef MATRIX_REPORT_BATCH
    usb_flush_batched_keys();
#endif
    update_mods(&s_weak_mods, s_weak_refs, mod_mask, pressed);
    bool key_changed = false;
#ifdef DMK_KEY_OVERRIDE_COUNT
    key_changed = cancel_overrides(pressed && (keycode || mod_mask));
#endif
    bool mod_changed = sync_report_modifiers();
    if (keycode != 0) {
        key_changed |= pressed ? add_key_to_report(keycode) : del_key_from_report(keycode);
    }

    if (mod_changed || key_changed) {
        USB_HID_SendReport(&current_report);
    }
}

#ifdef MIDI_USB
#include "tusb.h"

static inline void midi_write(const uint8_t *pkt) {
    tud_midi_packet_write(pkt);
}

void tud_midi_rx_cb(uint8_t itf) {
    (void)itf;
    uint8_t packet[4];
    while (tud_midi_available()) {
        if (tud_midi_packet_read(packet)) {
            hooks_dispatch_midi_receive(packet);
        }
    }
}

void usb_send_midi_noteon(uint8_t chan, uint8_t note, uint8_t vel) {
    uint8_t packet[4] = {0x09, 0x90 | (chan & 0x0F), note & 0x7F, vel & 0x7F};
    midi_write(packet);
}
void usb_send_midi_noteoff(uint8_t chan, uint8_t note, uint8_t vel) {
    uint8_t packet[4] = {0x08, 0x80 | (chan & 0x0F), note & 0x7F, vel & 0x7F};
    midi_write(packet);
}
void usb_send_midi_cc(uint8_t chan, uint8_t cc, uint8_t val) {
    uint8_t packet[4] = {0x0B, 0xB0 | (chan & 0x0F), cc & 0x7F, val & 0x7F};
    midi_write(packet);
}
void usb_send_midi_pitchbend(uint8_t chan, int16_t val) {
    uint16_t pb = (uint16_t)(val + 8192);
    uint8_t packet[4] = {0x0E, 0xE0 | (chan & 0x0F), pb & 0x7F, (pb >> 7) & 0x7F};
    midi_write(packet);
}
#endif

__attribute__((weak)) bool keyboard_paranoid_mode(void) {
    return false;
}
