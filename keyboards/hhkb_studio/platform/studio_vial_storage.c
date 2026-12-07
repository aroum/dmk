// Non-volatile VIAL storage (keymap + settings) for the HHKB Studio only.
//
// The Studio linker script reserves flash 0x08008400..0x0802F000 for the
// application, so pages 94+ (2 KiB each on the STM32L433) are free. We store
// the unified VIAL buffer there and expose the pointing-stick speed through the
// VIAL custom-value protocol. This file is compiled only for hhkb_studio, so it
// does not affect any other keyboard.
#include "studio_pointer.h"

#include "stm32l4xx.h"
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

// Pointer speed lives in a spare slot of the VIAL settings block.
#define STUDIO_POINTER_SPEED_SETTING 21
#define STUDIO_POINTER_SPEED_DEFAULT 100
// Mirrors VIAL_SETTINGS_MAGIC in dmk_core/features/vial.c (not exported).
#define STUDIO_SETTINGS_MAGIC UINT32_C(0x51534D31)

#define STUDIO_STORAGE_WORDS ((sizeof(vial_storage_data_t) + 3U) / 4U)
#define STUDIO_STORAGE_PAGES ((sizeof(vial_storage_data_t) + STUDIO_FLASH_PAGE_SIZE - 1U) / STUDIO_FLASH_PAGE_SIZE)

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

static void flash_erase_storage(void) {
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

bool vial_platform_storage_load(void) {
    vial_load_stored_data((const vial_storage_data_t *)STUDIO_VIAL_STORAGE_ADDR);
#ifdef DMK_VIAL_SETTINGS
    studio_pointer_set_speed((uint8_t)vial_settings_value(STUDIO_POINTER_SPEED_SETTING, STUDIO_POINTER_SPEED_DEFAULT));
#endif
    return true;
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = vial_eeprom_magic();
    if (memcmp((const void *)STUDIO_VIAL_STORAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0)
        return;
    flash_erase_storage();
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
    if (id == STUDIO_VIAL_RESET_ID) {
        if (op == 0x08) {
            response[3] = 0;
            return true;
        }
        // Reset keymap to the static defaults and clear settings.
        vial_storage_init_default();
        studio_pointer_set_speed(STUDIO_POINTER_SPEED_DEFAULT);
        vial_eeprom_save();
        return true;
    }

    if (id != STUDIO_VIAL_POINTER_SPEED_ID)
        return false;
    if (op == 0x08) {
        response[3] = studio_pointer_get_speed();
        return true;
    }
    const uint8_t value = request[3];
    studio_pointer_set_speed(value);
#ifdef DMK_VIAL_SETTINGS
    if (vial_storage.data.settings_magic != STUDIO_SETTINGS_MAGIC) {
        memset(vial_storage.data.settings, 0, sizeof(vial_storage.data.settings));
        vial_storage.data.settings_magic = STUDIO_SETTINGS_MAGIC;
    }
    vial_storage.data.settings[STUDIO_POINTER_SPEED_SETTING] = (uint16_t)value + 1U;
    vial_eeprom_save();
#endif
    return true;
}
