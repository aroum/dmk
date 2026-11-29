#include "hooks.h"
#include "rgb.h"

enum {
    LIGHTING_CHANNEL = 3,
    VIA_SET = 7,
    VIA_GET = 8,
    VIA_SAVE = 9,
};

static struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} pixels[RGB_NUM];

static void lighting_init(void) {
    for (unsigned index = 0; index < RGB_NUM; ++index)
        rgb_set_pixel_raw(index, 0);
}

DMK_HOOK_SUBSCRIBER(nizkoteno_lighting_hooks, .early_init = lighting_init);

bool via_custom_value_command_kb(const uint8_t *request, uint8_t *response) {
    if (request[1] != LIGHTING_CHANNEL)
        return false;
    if (request[0] == VIA_SAVE)
        return true; // Lighting starts off on every boot.

    unsigned id = request[2];
    if (id == 0 || id > RGB_NUM * 3)
        return false;
    unsigned index = (id - 1) / 3;
    uint8_t *component[] = {&pixels[index].red, &pixels[index].green, &pixels[index].blue};
    uint8_t *value = component[(id - 1) % 3];
    if (request[0] == VIA_GET) {
        response[3] = *value;
        return true;
    }
    if (request[0] != VIA_SET)
        return false;

    *value = request[3];
    uint32_t color = ((uint32_t)pixels[index].red << 16) |
                     ((uint32_t)pixels[index].green << 8) | pixels[index].blue;
    rgb_set_pixel_raw(index, color);
    return true;
}
