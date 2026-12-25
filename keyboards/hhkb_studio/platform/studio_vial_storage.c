// Non-volatile VIAL storage (keymap + settings) for the HHKB Studio only.
//
// The Studio linker script reserves flash 0x08008400..0x0802F000 for the
// application, so pages 94+ (2 KiB each on the STM32L433) are free. We store
// the unified VIAL buffer there and expose the pointing-stick speed through the
// VIAL custom-value protocol. This file is compiled only for hhkb_studio, so it
// does not affect any other keyboard.
#include "studio_behavior.h"
#include "studio_dip.h"
#include "studio_pointer.h"
#include "studio_power.h"
#include "studio_radio.h"
#ifdef STUDIO_LANGUAGE_MODEL
#include "studio_completion.h"
#endif
#include "dmk_fmt.h"
#include "hold_tap.h"
#include "keys.h"
#include "socd.h"

#include "FreeRTOS.h"
#include "stm32l4xx.h"
#include "task.h"
#include "vial.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define STUDIO_VIAL_STORAGE_ADDR 0x0802F000UL
#define STUDIO_FLASH_PAGE_SIZE 2048UL
#define STUDIO_FLASH_BASE 0x08000000UL

// VIAL custom-value IDs (channel 0), matched by the via.json "menus" controls.
#define STUDIO_VIAL_POINTER_SPEED_ID 70
#define STUDIO_VIAL_RESET_ID 71
#define STUDIO_VIAL_POWER_SAVING_ID 73
#define STUDIO_VIAL_SLEEP_MINUTES_ID 74
#define STUDIO_VIAL_MATRIX_WAKE_ID 75
#define STUDIO_VIAL_SCROLL_X_SPEED_ID 76
#define STUDIO_VIAL_SCROLL_Y_SPEED_ID 77
#define STUDIO_VIAL_POINTER_DIAG_ID 78
#define STUDIO_VIAL_STICK_X_DEADZONE_ID 79
#define STUDIO_VIAL_STICK_Y_DEADZONE_ID 80
#define STUDIO_VIAL_SLIDER_LEFT_DEADZONE_ID 81
#define STUDIO_VIAL_SLIDER_RIGHT_DEADZONE_ID 82
#define STUDIO_VIAL_SLIDER_BOTTOM_LEFT_DEADZONE_ID 83
#define STUDIO_VIAL_SLIDER_BOTTOM_RIGHT_DEADZONE_ID 84
#define STUDIO_VIAL_PAD_DIAG_ID 85
#define STUDIO_VIAL_DIP_DIAG_ID 86

enum {
    STUDIO_VIA_TAPPING_TERM = 87,
    STUDIO_VIA_PERMISSIVE_HOLD,
    STUDIO_VIA_TAP_PREFERRED,
    STUDIO_VIA_QUICK_TAP,
    STUDIO_VIA_GESC_IGNORE,
    STUDIO_VIA_GESC_ALT,
    STUDIO_VIA_GESC_CTRL,
    STUDIO_VIA_GESC_GUI,
    STUDIO_VIA_GESC_SHIFT,
    STUDIO_VIA_LED_MODE,
    STUDIO_VIA_BT_PROFILE,
    STUDIO_VIA_BT_PAIR,
    STUDIO_VIA_BT_STATUS,
    STUDIO_VIA_FIRMWARE_VERSION,
    STUDIO_VIA_MATRIX_RATE,
    STUDIO_VIA_SOCD_FIRST,
    STUDIO_VIA_AUTOCOMPLETE = STUDIO_VIA_SOCD_FIRST + 5,
    STUDIO_VIA_LED_COLOR,
    STUDIO_VIA_LED_CUSTOM_COLOR,
    STUDIO_VIA_LED_FIRST,
    STUDIO_VIA_LED_END = STUDIO_VIA_LED_FIRST + 8,
    STUDIO_VIA_AUTOCORRECT = STUDIO_VIA_LED_END,
};

enum {
    STUDIO_LED_HUE_SETTING = 0,
    STUDIO_LED_SATURATION_SETTING = 1,
    STUDIO_TAP_PREFERRED_SETTING = 30,
    STUDIO_GESC_IGNORE_SETTING,
    STUDIO_GESC_OVERRIDES_SETTING,
    STUDIO_LED_MODE_SETTING,
    STUDIO_SOCD_SETTING,
    STUDIO_AUTOCOMPLETE_SETTING,
    STUDIO_LED_FIRST_SETTING,
    STUDIO_AUTOCORRECT_SETTING = STUDIO_LED_FIRST_SETTING + 12,
#ifdef STUDIO_JIS
    STUDIO_FRONT_PAD_LAYOUT_SETTING,
#endif
};

// Pointer/scroll speeds are stored in tenths of a percent (1000 = 100.0 = 1x).
#define STUDIO_POINTER_SPEED_SETTING 21
#define STUDIO_POINTER_SPEED_DEFAULT 1000
// Deadzones in tenths (30 = 3.0). Slots free of the Vial QS IDs
// (2, 6, 7, 9..18, 22, 25).
#define STUDIO_STICK_X_DEADZONE_SETTING 5
#define STUDIO_STICK_Y_DEADZONE_SETTING 8
#define STUDIO_SLIDER_LEFT_DEADZONE_SETTING 26
#define STUDIO_SLIDER_RIGHT_DEADZONE_SETTING 27
#define STUDIO_SLIDER_BOTTOM_LEFT_DEADZONE_SETTING 28
#define STUDIO_SLIDER_BOTTOM_RIGHT_DEADZONE_SETTING 29
#define STUDIO_STICK_DEADZONE_DEFAULT 0  // off by default
#define STUDIO_SLIDER_DEADZONE_DEFAULT 0 // off by default
// Scroll speed slots are free of the Vial QS IDs (2, 6, 7, 9..18, 22, 25).
#define STUDIO_SCROLL_X_SPEED_SETTING 3
#define STUDIO_SCROLL_Y_SPEED_SETTING 4
#define STUDIO_SCROLL_SPEED_DEFAULT 1000
// Unused by Vial QS IDs; do not use 22 (permissive hold) or 25 (quick tap).
#define STUDIO_BT_SLOT_SETTING 24
// Mirrors VIAL_SETTINGS_MAGIC in dmk_core/features/vial.c (not exported).
#define STUDIO_SETTINGS_MAGIC UINT32_C(0x51534D31)

#ifdef HHKB_STUDIO_KEY_OVERRIDES
#define STUDIO_OVERRIDE_MAGIC UINT32_C(0x4B4F5631)
#define STUDIO_OVERRIDE_FIRST 144
#define STUDIO_OVERRIDE_STATUS 208
_Static_assert(STUDIO_OVERRIDE_FIRST + sizeof(hhkb_key_overrides) == STUDIO_OVERRIDE_STATUS,
               "Studio override controls must end before the save status ID");
#endif

#define STUDIO_STORAGE_WORDS ((sizeof(vial_storage_data_t) + 3U) / 4U)
#define STUDIO_STORAGE_PAGES ((sizeof(vial_storage_data_t) + STUDIO_FLASH_PAGE_SIZE - 1U) / STUDIO_FLASH_PAGE_SIZE)

// The app image reserves 0x08008400..0x0802F000; storage lives at 0x0802F000
// through the end of the 256 KiB flash. Guard both the alignment and the size
// at compile time so a settings save can never erase the app or overflow flash.
_Static_assert((STUDIO_VIAL_STORAGE_ADDR - STUDIO_FLASH_BASE) % STUDIO_FLASH_PAGE_SIZE == 0,
               "Studio Vial storage address must be flash-page aligned");
_Static_assert(STUDIO_STORAGE_PAGES *STUDIO_FLASH_PAGE_SIZE <= 0x08040000UL - STUDIO_VIAL_STORAGE_ADDR,
               "Studio Vial storage exceeds the reserved flash region");

static void flash_unlock(void) {
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = 0x45670123UL;
        FLASH->KEYR = 0xCDEF89ABUL;
    }
}

static void flash_wait(void) {
    while (FLASH->SR & FLASH_SR_BSY) {
    }
}

static void flash_clear_flags(void) {
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_PROGERR | FLASH_SR_SIZERR | FLASH_SR_PGAERR | FLASH_SR_PGSERR | FLASH_SR_WRPERR;
}

// Erase the DMK-owned settings pages at 0x0802F000. This never touches the
// stock external I2C EEPROM at 0x54, so stock settings survive. Callable at
// boot before FreeRTOS starts (register-level flash only).
void studio_storage_erase_early(void) {
    flash_unlock();
    flash_wait();
    for (unsigned p = 0; p < STUDIO_STORAGE_PAGES; ++p) {
        const uint32_t addr = STUDIO_VIAL_STORAGE_ADDR + p * STUDIO_FLASH_PAGE_SIZE;
        const uint32_t page = (addr - STUDIO_FLASH_BASE) / STUDIO_FLASH_PAGE_SIZE;
        flash_clear_flags();
        FLASH->CR |= FLASH_CR_PER;
        FLASH->CR = (FLASH->CR & ~FLASH_CR_PNB) | ((page << FLASH_CR_PNB_Pos) & FLASH_CR_PNB);
        FLASH->CR |= FLASH_CR_STRT;
        flash_wait();
        FLASH->CR &= ~FLASH_CR_PER;
    }
    FLASH->CR |= FLASH_CR_LOCK;
}

static void flash_program_storage(void) {
    const uint32_t *src = (const uint32_t *)&vial_storage.data;
    volatile uint32_t *dst = (volatile uint32_t *)STUDIO_VIAL_STORAGE_ADDR;
    flash_unlock();
    flash_wait();
    FLASH->CR |= FLASH_CR_PG;
    for (unsigned i = 0; i < STUDIO_STORAGE_WORDS; i += 2) {
        flash_clear_flags();
        dst[i] = src[i];
        dst[i + 1] = (i + 1 < STUDIO_STORAGE_WORDS) ? src[i + 1] : 0xFFFFFFFFUL;
        flash_wait();
    }
    FLASH->CR &= ~FLASH_CR_PG;
    FLASH->CR |= FLASH_CR_LOCK;
}

static volatile uint8_t pending_bt_slot = 0xff;

uint8_t studio_radio_last_slot(void) {
    if (pending_bt_slot < 4)
        return pending_bt_slot;
    const uint16_t slot = vial_settings_value(STUDIO_BT_SLOT_SETTING, 0);
    return slot < 4 ? (uint8_t)slot : 0;
}

void studio_radio_save_slot(uint8_t slot) {
    if (slot < 4)
        pending_bt_slot = slot;
}

// Commit settings from the USB/storage owner task, never concurrently with
// its flash writer. On battery that task still services Vial storage.
void vial_keyboard_eeprom_task(void) {
    taskENTER_CRITICAL();
    const uint8_t slot = pending_bt_slot;
    pending_bt_slot = 0xff;
    taskEXIT_CRITICAL();
    if (slot > 3)
        return;
    if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
        memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
        vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
    }
    if (vial_storage.data.settings[STUDIO_BT_SLOT_SETTING] != slot + 1U) {
        vial_storage.data.settings[STUDIO_BT_SLOT_SETTING] = (uint16_t)slot + 1U;
        vial_eeprom_save();
    }
}

static bool update_setting(uint8_t slot, uint16_t value) {
    if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
        memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
        vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
    }
    if (vial_storage.data.settings[slot] == value + 1U)
        return false;
    vial_storage.data.settings[slot] = value + 1U;
    return true;
}

static void save_setting(uint8_t slot, uint16_t value) {
    if (update_setting(slot, value))
        vial_eeprom_save();
}

uint16_t hold_tap_config_value(uint8_t id) {
    switch (id) {
    case 0:
        return vial_settings_value(VIAL_QS_TAPPING_TERM, TAPPING_TERM_DEFAULT);
    case 1:
        return vial_settings_value(VIAL_QS_PERMISSIVE_HOLD, DMK_PERMISSIVE_HOLD_ENABLED);
    case 2:
        return vial_settings_value(STUDIO_TAP_PREFERRED_SETTING, 0);
    case 3:
        return vial_settings_value(VIAL_QS_QUICK_TAP_TERM, QUICK_TAP_TERM);
    default:
        return 0;
    }
}

uint8_t studio_gesc_ignore(void) {
    return vial_settings_value(STUDIO_GESC_IGNORE_SETTING, 0) & 3U;
}

uint8_t studio_gesc_overrides(void) {
    return vial_settings_value(STUDIO_GESC_OVERRIDES_SETTING, 0) & 15U;
}

uint8_t studio_indicator_mode(void) {
    return vial_settings_value(STUDIO_LED_MODE_SETTING, STUDIO_LED_MODE_CAPS);
}

// The low byte is VIA hue. Bit 8 enables the custom idle color.
#define STUDIO_LED_CUSTOM_COLOR (1U << 8)

bool studio_indicator_color(uint8_t *hue, uint8_t *saturation) {
    const uint16_t setting = vial_settings_value(STUDIO_LED_HUE_SETTING, 0);
    *hue = (uint8_t)setting;
    *saturation = vial_settings_value(STUDIO_LED_SATURATION_SETTING, 255);
    return (setting & STUDIO_LED_CUSTOM_COLOR) != 0;
}

static bool indicator_event_valid(uint16_t event) {
    return event <= STUDIO_LED_EVENT_DEFAULT_2 || event == STUDIO_LED_EVENT_HEARTBEAT;
}

// Append three settings per LED to preserve existing EEPROM offsets.
uint8_t studio_indicator_event(unsigned led, uint8_t *hue, uint8_t *saturation) {
    const unsigned slot = STUDIO_LED_FIRST_SETTING + 3U * led;
    const uint16_t event = vial_settings_value(slot, STUDIO_LED_EVENT_AUTO);
    *hue = vial_settings_value(slot + 1, 0);
    *saturation = vial_settings_value(slot + 2, 255);
    return indicator_event_valid(event) ? event : STUDIO_LED_EVENT_AUTO;
}

static TickType_t scan_window_start;
static uint32_t scan_count;
static volatile TickType_t last_scan;
static volatile uint32_t scans_per_second;

void dmk_matrix_scan_observed(void) {
    const TickType_t now = xTaskGetTickCount();
    last_scan = now;
    const TickType_t elapsed = now - scan_window_start;
    if (elapsed >= configTICK_RATE_HZ) {
        scans_per_second = scan_count * configTICK_RATE_HZ / elapsed;
        scan_window_start = now;
        scan_count = 0;
    }
    ++scan_count;
}

static bool studio_behavior_via(uint8_t const *request, uint8_t *response) {
    const bool get = request[0] == 0x08;
    const uint8_t id = request[2];
    const uint8_t value = request[3];
    static const struct {
        uint8_t slot;
        uint16_t fallback, min, max;
    } behavior[] = {
        {VIAL_QS_TAPPING_TERM, TAPPING_TERM_DEFAULT, 1, 60000},
        {VIAL_QS_PERMISSIVE_HOLD, DMK_PERMISSIVE_HOLD_ENABLED, 0, 1},
        {STUDIO_TAP_PREFERRED_SETTING, 0, 0, 1},
        {VIAL_QS_QUICK_TAP_TERM, QUICK_TAP_TERM, 0, 60000},
        {STUDIO_GESC_IGNORE_SETTING, 0, 0, 3},
    };
    if (id <= STUDIO_VIA_GESC_IGNORE) {
        const unsigned index = id - STUDIO_VIA_TAPPING_TERM;
        const bool wide = behavior[index].max > UINT8_MAX;
        const uint16_t setting = vial_settings_value(behavior[index].slot, behavior[index].fallback);
        if (get) {
            response[3] = wide ? setting >> 8 : setting;
            if (wide)
                response[4] = setting;
            return true;
        }
        const uint16_t decoded = wide ? ((uint16_t)value << 8) | request[4] : value;
        if (decoded < behavior[index].min || decoded > behavior[index].max)
            return false;
        save_setting(behavior[index].slot, decoded);
        return true;
    }
    if (id <= STUDIO_VIA_GESC_SHIFT) {
        const uint8_t bit = 1U << (id - STUDIO_VIA_GESC_ALT);
        const uint8_t overrides = studio_gesc_overrides();
        if (get)
            response[3] = (overrides & bit) != 0;
        else if (value <= 1)
            save_setting(STUDIO_GESC_OVERRIDES_SETTING, value ? overrides | bit : overrides & ~bit);
        else
            return false;
        return true;
    }

    if (id >= STUDIO_VIA_LED_FIRST && id < STUDIO_VIA_LED_END) {
        const unsigned control = id - STUDIO_VIA_LED_FIRST;
        const unsigned led = control / 2U;
        const unsigned slot = STUDIO_LED_FIRST_SETTING + 3U * led;
        uint8_t hue, saturation;
        const uint8_t event = studio_indicator_event(led, &hue, &saturation);
        if (control % 2U) {
            if (get) {
                response[3] = hue;
                response[4] = saturation;
            } else {
                const bool hue_changed = update_setting(slot + 1, value);
                const bool saturation_changed = update_setting(slot + 2, request[4]);
                if (hue_changed || saturation_changed)
                    vial_eeprom_save();
            }
        } else if (get) {
            response[3] = event;
        } else if (indicator_event_valid(value)) {
            save_setting(slot, value);
        } else {
            return false;
        }
        return true;
    }

    switch (id) {
    case STUDIO_VIA_LED_MODE:
        if (get)
            response[3] = studio_indicator_mode();
        else if (value <= STUDIO_LED_MODE_BLE)
            save_setting(STUDIO_LED_MODE_SETTING, value);
        else
            return false;
        return true;
    case STUDIO_VIA_LED_COLOR:
    case STUDIO_VIA_LED_CUSTOM_COLOR: {
        uint8_t hue, saturation;
        const bool enabled = studio_indicator_color(&hue, &saturation);
        if (id == STUDIO_VIA_LED_COLOR) {
            if (get) {
                response[3] = hue;
                response[4] = saturation;
            } else {
                const bool hue_changed =
                    update_setting(STUDIO_LED_HUE_SETTING, value | (enabled ? STUDIO_LED_CUSTOM_COLOR : 0));
                const bool saturation_changed = update_setting(STUDIO_LED_SATURATION_SETTING, request[4]);
                if (hue_changed || saturation_changed)
                    vial_eeprom_save();
            }
        } else if (get) {
            response[3] = enabled;
        } else if (value <= 1) {
            save_setting(STUDIO_LED_HUE_SETTING, hue | (value ? STUDIO_LED_CUSTOM_COLOR : 0));
        } else {
            return false;
        }
        return true;
    }
    case STUDIO_VIA_BT_PROFILE:
    case STUDIO_VIA_BT_PAIR:
        if (get) {
            response[3] = id == STUDIO_VIA_BT_PROFILE ? studio_radio_selected_profile() : 0;
            return true;
        }
        return !value || studio_radio_profile_action(value, id == STUDIO_VIA_BT_PAIR);
    case STUDIO_VIA_BT_STATUS:
        if (get) {
            const uint8_t profile = studio_radio_connected_profile();
            if (profile)
                dmk_snprintf((char *)&response[3], 29, "BLE profile %u connected", (unsigned)profile);
            else
                dmk_snprintf((char *)&response[3], 29, "%s", studio_radio_usb_enabled() ? "USB" : "BLE disconnected");
        }
        return get;
    case STUDIO_VIA_FIRMWARE_VERSION:
        if (get)
            dmk_snprintf((char *)&response[3], 29, "%s", DMK_FW_VERSION);
        return get;
    case STUDIO_VIA_MATRIX_RATE:
        if (get) {
            const uint32_t rate = xTaskGetTickCount() - last_scan >= configTICK_RATE_HZ ? 0 : scans_per_second;
            dmk_snprintf((char *)&response[3], 29, "%u scans/s", (unsigned)rate);
        }
        return get;
    default:
        if (!socd_via(request[0], id - STUDIO_VIA_SOCD_FIRST + SOCD_VIA_FIRST, value, &response[3]))
            return false;
        if (!get)
            save_setting(STUDIO_SOCD_SETTING, socd_config);
        return true;
    }
}

#ifdef STUDIO_JIS
static void migrate_front_pad_slots(void) {
    if (vial_settings_value(STUDIO_FRONT_PAD_LAYOUT_SETTING, 0))
        return;

    // The legacy front gestures shared physical key slots. Keep those
    // mappings intact and initialize only unassigned dedicated slots.
    const uint32_t defaults[] = {MS_WH_LEFT, MS_WH_RIGHT, MS_WH_LEFT, MS_WH_RIGHT};
    for (unsigned i = 0; i < sizeof(defaults) / sizeof(defaults[0]); ++i) {
        const unsigned index = STUDIO_FRONT_PAD_ROW * NUM_COLS + STUDIO_FRONT_PAD_FIRST_COL + i;
        if (!dynamic_keymap[0][index])
            dynamic_keymap[0][index] = defaults[i];
    }
    save_setting(STUDIO_FRONT_PAD_LAYOUT_SETTING, 1);
}
#endif

bool vial_platform_storage_load(void) {
    vial_load_stored_data((const vial_storage_data_t *)STUDIO_VIAL_STORAGE_ADDR);
#ifdef HHKB_STUDIO_KEY_OVERRIDES
    if (vial_storage.data.key_overrides_magic != STUDIO_OVERRIDE_MAGIC) {
        vial_storage.data.key_overrides_magic = 0;
        memset(hhkb_key_overrides, 0, sizeof(hhkb_key_overrides));
    }
#endif
#ifdef DMK_VIAL_SETTINGS
    // Older builds wrote only slots 0–25. Erased words in the extension
    // must behave as unset and must not leak into pointer or behavior settings.
    for (unsigned slot = STUDIO_SLIDER_LEFT_DEADZONE_SETTING; slot < DMK_VIAL_SETTINGS_COUNT; ++slot)
        if (vial_storage.data.settings[slot] == UINT16_MAX)
            vial_storage.data.settings[slot] = 0;
#ifdef STUDIO_JIS
    migrate_front_pad_slots();
#endif
    socd_config = vial_settings_value(STUDIO_SOCD_SETTING, 0);
#ifdef STUDIO_LANGUAGE_MODEL
    studio_completion_set_enabled(vial_settings_value(STUDIO_AUTOCOMPLETE_SETTING, 0) == 1);
    studio_autocorrect_set_enabled(vial_settings_value(STUDIO_AUTOCORRECT_SETTING, 0) == 1);
#endif
    studio_pointer_set_speed(vial_settings_value(STUDIO_POINTER_SPEED_SETTING, STUDIO_POINTER_SPEED_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_X,
                                vial_settings_value(STUDIO_STICK_X_DEADZONE_SETTING, STUDIO_STICK_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_Y,
                                vial_settings_value(STUDIO_STICK_Y_DEADZONE_SETTING, STUDIO_STICK_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_LEFT, vial_settings_value(STUDIO_SLIDER_LEFT_DEADZONE_SETTING,
                                                                           STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_RIGHT, vial_settings_value(STUDIO_SLIDER_RIGHT_DEADZONE_SETTING,
                                                                            STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(
        STUDIO_DZ_SLIDER_BOTTOM_LEFT,
        vial_settings_value(STUDIO_SLIDER_BOTTOM_LEFT_DEADZONE_SETTING, STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(
        STUDIO_DZ_SLIDER_BOTTOM_RIGHT,
        vial_settings_value(STUDIO_SLIDER_BOTTOM_RIGHT_DEADZONE_SETTING, STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_scroll_speed(vial_settings_value(STUDIO_SCROLL_X_SPEED_SETTING, STUDIO_SCROLL_SPEED_DEFAULT),
                                    vial_settings_value(STUDIO_SCROLL_Y_SPEED_SETTING, STUDIO_SCROLL_SPEED_DEFAULT));
#endif
    return true;
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = vial_eeprom_magic();
    if (memcmp((const void *)STUDIO_VIAL_STORAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0)
        return;
    studio_storage_erase_early();
    flash_program_storage();
}

bool via_custom_value_command_kb(uint8_t const *request, uint8_t *response) {
    if (request[1] != 0)
        return false;
    const uint8_t op = request[0];
    if (op == 0x09) // VIA_CUSTOM_SAVE is handled by the generic vial_eeprom_save path.
        return true;
    if (op != 0x08 && op != 0x07)
        return false;

    const uint8_t id = request[2];
#ifdef HHKB_STUDIO_KEY_OVERRIDES
    if (id >= STUDIO_OVERRIDE_FIRST && id < STUDIO_OVERRIDE_STATUS) {
        const unsigned index = id - STUDIO_OVERRIDE_FIRST;
        const uint8_t value = request[3];
        uint8_t *field = (uint8_t *)hhkb_key_overrides + index;
        if (op == 0x08) {
            response[3] = *field;
        } else if ((index % 4 == 0 && value > 15) ||
                   (index % 4 == 1 && value >= DYNAMIC_KEYMAP_MAX_LAYERS) ||
                   (index % 4 >= 2 && value && (value < HID_KEY_A || value > HID_KEY_EXSEL))) {
            response[0] = 0xFF;
        } else if (*field != value) {
            *field = value;
            vial_storage.data.key_overrides_magic = STUDIO_OVERRIDE_MAGIC;
            vial_eeprom_save();
        }
        return true;
    }
    if (id == STUDIO_OVERRIDE_STATUS && op == 0x08) {
        const vial_storage_data_t *stored = (const vial_storage_data_t *)STUDIO_VIAL_STORAGE_ADDR;
        const bool saved = stored->magic == vial_eeprom_magic() &&
                           stored->key_overrides_magic == vial_storage.data.key_overrides_magic &&
                           memcmp(stored->key_overrides, hhkb_key_overrides, sizeof(hhkb_key_overrides)) == 0;
        strcpy((char *)&response[3], saved ? "Saved" : "Pending");
        return true;
    }
#endif
    if (id == STUDIO_VIA_AUTOCOMPLETE || id == STUDIO_VIA_AUTOCORRECT) {
#ifdef STUDIO_LANGUAGE_MODEL
        const bool autocorrect = id == STUDIO_VIA_AUTOCORRECT;
        const uint8_t setting = autocorrect ? STUDIO_AUTOCORRECT_SETTING : STUDIO_AUTOCOMPLETE_SETTING;
        if (op == 0x08) {
            response[3] = vial_settings_value(setting, 0) == 1;
            return true;
        }
        if (request[3] > 1)
            return false;
        save_setting(setting, request[3]);
        if (autocorrect)
            studio_autocorrect_set_enabled(request[3] != 0);
        else
            studio_completion_set_enabled(request[3] != 0);
        return true;
#else
        response[3] = 0;
        return op == 0x08 || request[3] == 0;
#endif
    }
    if (id >= STUDIO_VIA_TAPPING_TERM && id < STUDIO_VIA_LED_END)
        return studio_behavior_via(request, response);
#ifdef STUDIO_RADIO_DIAGNOSTICS
    if (id == 72) {
        if (op != 0x08)
            return false; // Strictly GET-only
        studio_radio_diagnostics(request, response);
        return true;
    }
#endif
    if (id == STUDIO_VIAL_RESET_ID) {
        if (op == 0x08) {
            response[3] = 0;
            return true;
        }
        // Reset keymap to the static defaults and clear settings.
        vial_storage_init_default();
        socd_config = 0;
#ifdef STUDIO_LANGUAGE_MODEL
        studio_completion_set_enabled(false);
        studio_autocorrect_set_enabled(false);
#endif
        studio_pointer_set_speed(STUDIO_POINTER_SPEED_DEFAULT);
        studio_pointer_set_deadzone(STUDIO_DZ_STICK_X, STUDIO_STICK_DEADZONE_DEFAULT);
        studio_pointer_set_deadzone(STUDIO_DZ_STICK_Y, STUDIO_STICK_DEADZONE_DEFAULT);
        studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_LEFT, STUDIO_SLIDER_DEADZONE_DEFAULT);
        studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_RIGHT, STUDIO_SLIDER_DEADZONE_DEFAULT);
        studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_LEFT, STUDIO_SLIDER_DEADZONE_DEFAULT);
        studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_RIGHT, STUDIO_SLIDER_DEADZONE_DEFAULT);
        studio_pointer_set_scroll_speed(STUDIO_SCROLL_SPEED_DEFAULT, STUDIO_SCROLL_SPEED_DEFAULT);
        vial_eeprom_save();
        return true;
    }

    if (id == STUDIO_VIAL_POWER_SAVING_ID) {
        if (op == 0x08) {
            response[3] = (uint8_t)studio_power_saving_enabled();
            return true;
        }
        const bool enabled = request[3] != 0;
#ifdef DMK_VIAL_SETTINGS
        if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
            memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
            vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
        }
        vial_storage.data.settings[STUDIO_POWER_SAVING_SETTING] = enabled ? 2U : 1U;
        vial_eeprom_save();
#endif
        return true;
    }

    if (id == STUDIO_VIAL_SLEEP_MINUTES_ID) {
        if (op == 0x08) {
            response[3] = studio_power_sleep_minutes();
            return true;
        }
        const uint8_t minutes = request[3];
#ifdef DMK_VIAL_SETTINGS
        if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
            memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
            vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
        }
        vial_storage.data.settings[STUDIO_SLEEP_MINUTES_SETTING] = (uint16_t)minutes + 1U;
        vial_eeprom_save();
#endif
        return true;
    }

    if (id == STUDIO_VIAL_MATRIX_WAKE_ID) {
        if (op == 0x08) {
            response[3] = (uint8_t)studio_power_matrix_wake();
            return true;
        }
        const bool enabled = request[3] != 0;
#ifdef DMK_VIAL_SETTINGS
        if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
            memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
            vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
        }
        vial_storage.data.settings[STUDIO_MATRIX_WAKE_SETTING] = enabled ? 2U : 1U;
        vial_eeprom_save();
#endif
        return true;
    }

    if (id == STUDIO_VIAL_SCROLL_X_SPEED_ID) {
        if (op == 0x08) {
            const uint16_t v = studio_pointer_get_scroll_x_speed();
            response[3] = (uint8_t)(v >> 8);
            response[4] = (uint8_t)(v & 0xFF);
            return true;
        }
        const uint16_t value = ((uint16_t)request[3] << 8) | request[4];
        studio_pointer_set_scroll_speed(value, studio_pointer_get_scroll_y_speed());
#ifdef DMK_VIAL_SETTINGS
        if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
            memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
            vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
        }
        vial_storage.data.settings[STUDIO_SCROLL_X_SPEED_SETTING] = value + 1U;
        vial_eeprom_save();
#endif
        return true;
    }

    if (id == STUDIO_VIAL_SCROLL_Y_SPEED_ID) {
        if (op == 0x08) {
            const uint16_t v = studio_pointer_get_scroll_y_speed();
            response[3] = (uint8_t)(v >> 8);
            response[4] = (uint8_t)(v & 0xFF);
            return true;
        }
        const uint16_t value = ((uint16_t)request[3] << 8) | request[4];
        studio_pointer_set_scroll_speed(studio_pointer_get_scroll_x_speed(), value);
#ifdef DMK_VIAL_SETTINGS
        if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
            memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
            vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
        }
        vial_storage.data.settings[STUDIO_SCROLL_Y_SPEED_SETTING] = value + 1U;
        vial_eeprom_save();
#endif
        return true;
    }

    if (id == STUDIO_VIAL_POINTER_DIAG_ID) {
        if (op != 0x08)
            return false; // Strictly GET-only
        uint8_t data[6];
        studio_pointer_diagnostics(data);
        for (uint8_t i = 0; i < 6; ++i)
            response[3 + i] = data[i];
        return true;
    }

    if (id == STUDIO_VIAL_PAD_DIAG_ID) {
        if (op != 0x08)
            return false; // Strictly GET-only
        uint8_t data[4];
        studio_pads_diagnostics(data);
        for (uint8_t i = 0; i < 4; ++i)
            response[3 + i] = data[i];
        return true;
    }

    if (id == STUDIO_VIAL_DIP_DIAG_ID) {
        if (op != 0x08)
            return false; // Strictly GET-only
        uint16_t mask = 0;
        studio_dip_scan(&mask);
        response[3] = (uint8_t)(mask & 0xFF);
        response[4] = (uint8_t)(mask >> 8);
        return true;
    }

    if (id >= STUDIO_VIAL_STICK_X_DEADZONE_ID && id <= STUDIO_VIAL_SLIDER_BOTTOM_RIGHT_DEADZONE_ID) {
        static const uint8_t dz_axis[6] = {STUDIO_DZ_STICK_X,
                                           STUDIO_DZ_STICK_Y,
                                           STUDIO_DZ_SLIDER_LEFT,
                                           STUDIO_DZ_SLIDER_RIGHT,
                                           STUDIO_DZ_SLIDER_BOTTOM_LEFT,
                                           STUDIO_DZ_SLIDER_BOTTOM_RIGHT};
        static const uint8_t dz_setting[6] = {STUDIO_STICK_X_DEADZONE_SETTING,
                                              STUDIO_STICK_Y_DEADZONE_SETTING,
                                              STUDIO_SLIDER_LEFT_DEADZONE_SETTING,
                                              STUDIO_SLIDER_RIGHT_DEADZONE_SETTING,
                                              STUDIO_SLIDER_BOTTOM_LEFT_DEADZONE_SETTING,
                                              STUDIO_SLIDER_BOTTOM_RIGHT_DEADZONE_SETTING};
        const uint8_t i = id - STUDIO_VIAL_STICK_X_DEADZONE_ID;
        if (op == 0x08) {
            response[3] = (uint8_t)studio_pointer_get_deadzone(dz_axis[i]);
            return true;
        }
        const uint16_t value = request[3];
        studio_pointer_set_deadzone(dz_axis[i], value);
#ifdef DMK_VIAL_SETTINGS
        if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
            memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
            vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
        }
        vial_storage.data.settings[dz_setting[i]] = value + 1U;
        vial_eeprom_save();
#endif
        return true;
    }

    if (id != STUDIO_VIAL_POINTER_SPEED_ID)
        return false;
    if (op == 0x08) {
        const uint16_t v = studio_pointer_get_speed();
        response[3] = (uint8_t)(v >> 8);
        response[4] = (uint8_t)(v & 0xFF);
        return true;
    }
    const uint16_t value = ((uint16_t)request[3] << 8) | request[4];
    studio_pointer_set_speed(value);
#ifdef DMK_VIAL_SETTINGS
    if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
        memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
        vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
    }
    vial_storage.data.settings[STUDIO_POINTER_SPEED_SETTING] = value + 1U;
    vial_eeprom_save();
#endif
    return true;
}
