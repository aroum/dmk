#include "vial.h"

#ifdef VIAL
#include "flash_journal.h"
#include "flash_storage.h"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include "rgb.h"
#include <string.h>

#if configNUMBER_OF_CORES != 1
#error "RP flash persistence needs cross-core lockout before enabling SMP"
#endif

#define FLASH_STORAGE_OFFSET DMK_FLASH_OFFSET(DMK_FLASH_SECTOR_VIAL)
#define VIAL_BANK_SIZE (DMK_FLASH_VIAL_BANK_SECTORS * FLASH_SECTOR_SIZE)
_Static_assert(sizeof(vial_storage_t) <= FLASH_SECTOR_SIZE, "Vial storage exceeds the legacy size limit");
_Static_assert(DMK_JOURNAL_PAGE == FLASH_PAGE_SIZE, "Journal page size must match flash hardware");

extern char __flash_binary_end;

static uint32_t vial_bank_offset(unsigned bank) {
    return DMK_FLASH_OFFSET(bank ? DMK_FLASH_SECTOR_VIAL_BANK1 : DMK_FLASH_SECTOR_VIAL_BANK0);
}

static bool vial_journal_erase(unsigned bank) {
    for (size_t off = 0; off < VIAL_BANK_SIZE; off += FLASH_SECTOR_SIZE) {
        uint32_t ints = save_and_disable_interrupts();
        flash_range_erase(vial_bank_offset(bank) + off, FLASH_SECTOR_SIZE);
        restore_interrupts(ints);
    }
    return true;
}

static bool vial_journal_program(unsigned bank, size_t off, const uint8_t *page) {
    uint32_t ints = save_and_disable_interrupts();
    flash_range_program(vial_bank_offset(bank) + off, page, FLASH_PAGE_SIZE);
    restore_interrupts(ints);
    return true;
}

static dmk_journal_t vial_journal(void) {
    return (dmk_journal_t){
        .bank = {(const uint8_t *)(XIP_BASE + DMK_FLASH_OFFSET(DMK_FLASH_SECTOR_VIAL_BANK0)),
                 (const uint8_t *)(XIP_BASE + DMK_FLASH_OFFSET(DMK_FLASH_SECTOR_VIAL_BANK1))},
        .bank_size = VIAL_BANK_SIZE,
        .erase = vial_journal_erase,
        .program = vial_journal_program,
    };
}

bool vial_platform_storage_load(void) {
    dmk_journal_t journal = vial_journal();
    dmk_journal_record_t record = dmk_journal_latest(&journal, sizeof(vial_storage_data_t));
    if (!record.data) {
        const size_t legacy_size = offsetof(vial_storage_data_t, combo_scope_magic);
        record = dmk_journal_latest(&journal, legacy_size);
        if (record.data && ((const vial_storage_data_t *)record.data)->magic == vial_eeprom_magic()) {
            memset(&vial_storage, 0, sizeof(vial_storage));
            memcpy(&vial_storage.data, record.data, legacy_size);
            rgb_set_config(vial_storage.data.rgb_cfg);
            return true;
        }
    }
#if defined(DMK_VIAL_SETTINGS) && !defined(DMK_VIAL_SKIP_LEGACY_STORAGE)
    if (!record.data) {
        const size_t legacy_size = offsetof(vial_storage_data_t, settings_magic);
        record = dmk_journal_latest(&journal, legacy_size);
        if (record.data && ((const vial_storage_data_t *)record.data)->magic == vial_eeprom_magic()) {
            memset(&vial_storage, 0, sizeof(vial_storage));
            memcpy(&vial_storage.data, record.data, legacy_size);
            rgb_set_config(vial_storage.data.rgb_cfg);
            return true;
        }
    }
#endif
#ifdef DMK_VIAL_SKIP_LEGACY_STORAGE
    if (!record.data) {
        vial_storage_init_default();
        return true;
    }
#endif
    const vial_storage_data_t *stored =
        record.data ? (const void *)record.data : (const void *)(XIP_BASE + FLASH_STORAGE_OFFSET);
    vial_load_stored_data(stored);
    return true;
}

void vial_platform_storage_save_now(void) {
    // This also protects external/custom linker scripts that omit our assertion.
    if ((uintptr_t)&__flash_binary_end > XIP_BASE + DMK_FLASH_OFFSET(DMK_FLASH_RESERVED_SECTORS))
        return;
    vial_storage.data.magic = vial_eeprom_magic();
    rgb_get_config(vial_storage.data.rgb_cfg);
    dmk_journal_t journal = vial_journal();
    dmk_journal_record_t previous = dmk_journal_latest(&journal, offsetof(vial_storage_data_t, combo_scope_magic));
    (void)dmk_journal_save_migrating(&journal, &vial_storage.data, sizeof(vial_storage_data_t), previous);
}
#endif
