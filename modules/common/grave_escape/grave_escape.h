#ifndef DMK_GRAVE_ESCAPE_H
#define DMK_GRAVE_ESCAPE_H

#include <stdint.h>
#include <stdbool.h>

// VIA QK_GRAVE_ESCAPE (QK_GESC).
#define DMK_GESC 0x7c16u

bool grave_escape_active(void);

#endif
