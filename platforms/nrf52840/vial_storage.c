#include "vial.h"

#ifdef VIAL
#include "nrf_nvmc.h"
#include "rgb.h"
#include "task.h"
#include <string.h>

// Flash layout on nRF52840 (1 MB total: 0x00000000 - 0x00100000, 4 KB page size):
// SoftDevice / MBR: 0x00000000 - 0x00026000
// Application: 0x00026000 - 0x000E0000
// Bootloader + Bootloader settings: top pages (0x000F4000 - 0x00100000)
// Reserved page for Vial / RGB persistent storage: 0x000EE000 (1 page = 4096 bytes)
#define NRF_FLASH_STORAGE_PAGE_ADDR 0x000EE000UL

bool vial_platform_storage_load(void) {
    const vial_storage_data_t *flash_storage = (const vial_storage_data_t *)NRF_FLASH_STORAGE_PAGE_ADDR;
    vial_load_stored_data(flash_storage);
    return true;
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = vial_eeprom_magic();
    rgb_get_config(vial_storage.data.rgb_cfg);
    if (memcmp((const void *)NRF_FLASH_STORAGE_PAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0) {
        return;
    }

    taskENTER_CRITICAL();
    nrf_nvmc_page_erase(NRF_FLASH_STORAGE_PAGE_ADDR);
    nrf_nvmc_write_words(NRF_FLASH_STORAGE_PAGE_ADDR, (const uint32_t *)&vial_storage.data,
                         sizeof(vial_storage_data_t) / 4);
    taskEXIT_CRITICAL();
}
#endif
