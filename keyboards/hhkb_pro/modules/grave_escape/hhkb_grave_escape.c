#include "vial.h"
#include "keys.h"

bool via_to_keycode_kb(uint32_t dmk_key, uint16_t *out) {
    if (dmk_key != 0x7e00 && dmk_key != 0x7e01)
        return false;
    *out = 0;
    return true;
}

bool via_from_keycode_kb(uint16_t via_key, uint32_t *out) {
    if (via_key != 0x7e00 && via_key != 0x7e01)
        return false;
    *out = K_NULL;
    return true;
}
