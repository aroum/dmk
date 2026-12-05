#include "vial.h"

#ifdef VIAL
#include "bmcu_cru.h"
#include "bmcu_eflash.h"
#include "rgb.h"
#include "task.h"
#include <string.h>

// eFlash layout on Baikal BE-U1000:
// 256 KB total (0xA0000000 - 0xA003FFFF).
// TinyUF2 bootloader is at 0xA0000000 - 0xA0003FFF (16 KB).
// Application Flash is at 0xA0004000 - 0xA003FFFF (240 KB).
// We reserve the top 4 KB block (0xA003F000 - 0xA003FFFF) for non-volatile Vial/RGB config.
#define BAIKAL_FLASH_STORAGE_ADDR 0xA003F000UL

bool vial_platform_storage_load(void) {
    const vial_storage_data_t *flash_storage = (const vial_storage_data_t *)BAIKAL_FLASH_STORAGE_ADDR;
    vial_load_stored_data(flash_storage);
    return true;
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = vial_eeprom_magic();
    rgb_get_config(vial_storage.data.rgb_cfg);
    if (memcmp((const void *)BAIKAL_FLASH_STORAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0) {
        return;
    }

    CRU_Clocks_TypeDef cru_clocks;
    CRU_GetSystemClocksFreq(&cru_clocks);
    uint32_t cpu_freq = cru_clocks.CCLK_Frequency ? cru_clocks.CCLK_Frequency : 200000000;
    EFLASH_Init(cpu_freq);

    taskENTER_CRITICAL();
    // Erase the 4 sectors (1024 bytes each = 4096 bytes block)
    for (uint32_t addr = BAIKAL_FLASH_STORAGE_ADDR; addr < BAIKAL_FLASH_STORAGE_ADDR + 4096;
         addr += EFLASH_SECTOR_SIZE) {
        EFLASH_EraseSector(addr, EFLASH_MAIN_ARRAY);
    }

    const uint32_t *src_words = (const uint32_t *)&vial_storage.data;
    size_t word_count = sizeof(vial_storage_data_t) / 4;
    for (size_t i = 0; i < word_count; i++) {
        EFLASH_ProgramWord(BAIKAL_FLASH_STORAGE_ADDR + (i * 4), src_words[i], EFLASH_MAIN_ARRAY);
    }
    taskEXIT_CRITICAL();
}
#endif
