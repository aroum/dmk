#include "config.h"
#include "hooks.h"
#include "layers.h"
#include "piezo.h"
#include "rgb.h"

void dmk_piezo_note_feedback(uint8_t note, uint8_t velocity) {
    unsigned layer = layers_get_active();
    unsigned root = layer == PIEZO_LOWER ? 48 : layer == PIEZO_UPPER ? 72 : 60;
    static const uint8_t offsets[] = {0, 2, 4, 5, 7, 9, 11, 12};

    for (unsigned i = 0; i < sizeof(offsets); ++i)
        rgb_set_pixel_raw(i, note == root + offsets[i] ? (uint32_t)(velocity + 16) << 8 : 0);

    rgb_set_pixel_raw(8, layer == PIEZO_LOWER ? 0x002040 : 0);
    rgb_set_pixel_raw(9, layer == PIEZO_UPPER ? 0x400020 : 0);
}

static void layer_change(uint8_t layer) {
    (void)layer;
    dmk_piezo_refresh_feedback();
}

DMK_HOOK_SUBSCRIBER(nizkoteno_piezo_feedback_hooks, .layer_change = layer_change);
