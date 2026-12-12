// Non-volatile VIAL storage (keymap + settings) for the HHKB Studio only.
//
// The Studio linker script reserves flash 0x08008400..0x0802F000 for the
// application, so pages 94+ (2 KiB each on the STM32L433) are free. We store
// the unified VIAL buffer there and expose the pointing-stick speed through the
// VIAL custom-value protocol. This file is compiled only for hhkb_studio, so it
// does not affect any other keyboard.
#include "studio_pointer.h"
#include "studio_power.h"
#include "studio_radio.h"
#include "studio_dip.h"

#include "stm32l4xx.h"
#include "FreeRTOS.h"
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

#define STUDIO_STORAGE_WORDS ((sizeof(vial_storage_data_t) + 3U) / 4U)
#define STUDIO_STORAGE_PAGES ((sizeof(vial_storage_data_t) + STUDIO_FLASH_PAGE_SIZE - 1U) / STUDIO_FLASH_PAGE_SIZE)

// The app image reserves 0x08008400..0x0802F000; storage lives at 0x0802F000
// through the end of the 256 KiB flash. Guard both the alignment and the size
// at compile time so a settings save can never erase the app or overflow flash.
_Static_assert((STUDIO_VIAL_STORAGE_ADDR - STUDIO_FLASH_BASE) % STUDIO_FLASH_PAGE_SIZE == 0,
               "Studio Vial storage address must be flash-page aligned");
_Static_assert(STUDIO_STORAGE_PAGES * STUDIO_FLASH_PAGE_SIZE <= 0x08040000UL - STUDIO_VIAL_STORAGE_ADDR,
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
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_PROGERR | FLASH_SR_SIZERR | FLASH_SR_PGAERR | FLASH_SR_PGSERR |
                FLASH_SR_WRPERR;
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

bool vial_platform_storage_load(void) {
    vial_load_stored_data((const vial_storage_data_t *)STUDIO_VIAL_STORAGE_ADDR);
#ifdef DMK_VIAL_SETTINGS
    studio_pointer_set_speed(vial_settings_value(STUDIO_POINTER_SPEED_SETTING, STUDIO_POINTER_SPEED_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_X, vial_settings_value(STUDIO_STICK_X_DEADZONE_SETTING, STUDIO_STICK_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_STICK_Y, vial_settings_value(STUDIO_STICK_Y_DEADZONE_SETTING, STUDIO_STICK_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_LEFT, vial_settings_value(STUDIO_SLIDER_LEFT_DEADZONE_SETTING, STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_RIGHT, vial_settings_value(STUDIO_SLIDER_RIGHT_DEADZONE_SETTING, STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_LEFT, vial_settings_value(STUDIO_SLIDER_BOTTOM_LEFT_DEADZONE_SETTING, STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_deadzone(STUDIO_DZ_SLIDER_BOTTOM_RIGHT, vial_settings_value(STUDIO_SLIDER_BOTTOM_RIGHT_DEADZONE_SETTING, STUDIO_SLIDER_DEADZONE_DEFAULT));
    studio_pointer_set_scroll_speed(
        vial_settings_value(STUDIO_SCROLL_X_SPEED_SETTING, STUDIO_SCROLL_SPEED_DEFAULT),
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
#ifdef STUDIO_RADIO_DIAGNOSTICS
    if (id == 72) {
        if (op != 0x08) return false; // Strictly GET-only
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
        static const uint8_t dz_axis[6] = {STUDIO_DZ_STICK_X, STUDIO_DZ_STICK_Y,
                                            STUDIO_DZ_SLIDER_LEFT, STUDIO_DZ_SLIDER_RIGHT,
                                            STUDIO_DZ_SLIDER_BOTTOM_LEFT, STUDIO_DZ_SLIDER_BOTTOM_RIGHT};
        static const uint8_t dz_setting[6] = {STUDIO_STICK_X_DEADZONE_SETTING, STUDIO_STICK_Y_DEADZONE_SETTING,
                                               STUDIO_SLIDER_LEFT_DEADZONE_SETTING, STUDIO_SLIDER_RIGHT_DEADZONE_SETTING,
                                               STUDIO_SLIDER_BOTTOM_LEFT_DEADZONE_SETTING, STUDIO_SLIDER_BOTTOM_RIGHT_DEADZONE_SETTING};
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
