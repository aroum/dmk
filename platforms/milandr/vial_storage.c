#include "vial.h"

#ifdef VIAL
#include "MDR32FxQI_eeprom.h"
#include "MDR32FxQI_rst_clk.h"
#include "rgb.h"
#include <string.h>

#define EEPROM_STORAGE_ADDR 0x0801F000

bool vial_platform_storage_load(void) {
    const vial_storage_data_t *flash_storage = (const vial_storage_data_t *)EEPROM_STORAGE_ADDR;
    vial_load_stored_data(flash_storage);
    return true;
}

static __RAMFUNC void vial_eeprom_write_flash(void) {
    RST_CLK_PCLKcmd(RST_CLK_PCLK_EEPROM, ENABLE);
    EEPROM_SetLatency(EEPROM_Latency_3);
    __disable_irq();

    EEPROM_ErasePage(EEPROM_STORAGE_ADDR, EEPROM_Main_Bank_Select);
    const uint32_t *src_words = (const uint32_t *)&vial_storage.data;
    for (size_t i = 0; i < sizeof(vial_storage_data_t) / 4; i++) {
        EEPROM_ProgramWord(EEPROM_STORAGE_ADDR + (i * 4), EEPROM_Main_Bank_Select, src_words[i]);
    }
    EEPROM_UpdateDCache();
    __enable_irq();
}

void vial_platform_storage_save_now(void) {
    vial_storage.data.magic = vial_eeprom_magic();
    rgb_get_config(vial_storage.data.rgb_cfg);
    if (memcmp((const void *)EEPROM_STORAGE_ADDR, &vial_storage.data, sizeof(vial_storage_data_t)) == 0) {
        return;
    }
    vial_eeprom_write_flash();
}
#endif
