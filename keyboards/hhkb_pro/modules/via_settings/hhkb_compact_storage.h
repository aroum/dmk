#ifndef HHKB_COMPACT_STORAGE_H
#define HHKB_COMPACT_STORAGE_H
#include "ec_settings.h"
/* Load is for startup only. Saves are queued by the USB storage task; callers
 * never retain EEPROM pointers. */
bool hhkb_compact_load_cal(hhkb_eeprom_cal_t *cal);
void hhkb_compact_save_cal(const hhkb_eeprom_cal_t *cal);
bool hhkb_compact_writable(void);
bool hhkb_compact_reset(void);
/* Boot-time SW5+SW6 reset: no FreeRTOS or runtime storage initialization. */
bool hhkb_storage_erase_early(void);
uint16_t hhkb_storage_crc16(const uint8_t *data, size_t size);
const char *hhkb_compact_status(void);
#ifdef HHKB_KEY_OVERRIDE_COUNT
void hhkb_compact_override_changed(void);
#endif
#endif
