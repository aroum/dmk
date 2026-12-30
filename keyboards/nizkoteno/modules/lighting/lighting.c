#include "hooks.h"
#include "rgb.h"

enum {
    RGB_TEST_CHANNEL = 0,
    LIGHTING_CHANNEL = 3,
    VIA_SET = 7,
    VIA_GET = 8,
    VIA_SAVE = 9,
    RGB_VALUE_COUNT = 30,
    VALUES_PER_LED = 3,
};

typedef struct {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t enabled;
    uint8_t source;
    uint8_t hue;
    uint8_t saturation;
} Pixel;

static Pixel pixels[RGB_NUM];

static uint32_t picker_color(uint8_t hue, uint8_t saturation) {
    unsigned wheel = hue * 6u;
    unsigned low = 255 - saturation;
    unsigned rise = saturation * (wheel % 256) / 255;
    unsigned up = low + rise;
    unsigned down = 255 - rise;
    const uint8_t colors[6][3] = {
        {255, up, low}, {down, 255, low}, {low, 255, up}, {low, down, 255}, {up, low, 255}, {255, low, down},
    };
    const uint8_t *rgb = colors[wheel / 256];
    return ((uint32_t)rgb[0] << 16) | ((uint32_t)rgb[1] << 8) | rgb[2];
}

static void render_pixel(unsigned index) {
    const Pixel *pixel = &pixels[index];
    uint32_t color = 0;
    if (pixel->enabled) {
        if (pixel->source == 1)
            color = picker_color(pixel->hue, pixel->saturation);
        else
            color = ((uint32_t)pixel->red << 16) | ((uint32_t)pixel->green << 8) | pixel->blue;
    }
    rgb_set_pixel_raw(index, color);
}

static void lighting_init(void) {
    for (unsigned index = 0; index < RGB_NUM; ++index)
        rgb_set_pixel_raw(index, 0);
}

DMK_HOOK_SUBSCRIBER(nizkoteno_lighting_hooks, .early_init = lighting_init);

/* Scratch values for exercising VIA controls independently of the LED output. */
static uint8_t rgb_test_values[12][2] = {
    [10] = {100}, // Max Current %, whose range starts at 10.
};

static bool rgb_test_command(const uint8_t *request, uint8_t *response) {
    if (request[0] == VIA_SAVE)
        return true;

    unsigned id = request[2];
    if (id == 0 || id > sizeof(rgb_test_values) / sizeof(rgb_test_values[0]))
        return false;

    uint8_t *value = rgb_test_values[id - 1];
    bool is_color = id == 4 || id == 8 || id == 12;
    if (request[0] == VIA_GET) {
        response[3] = value[0];
        if (is_color)
            response[4] = value[1];
        return true;
    }
    if (request[0] != VIA_SET)
        return false;

    value[0] = request[3];
    if (is_color)
        value[1] = request[4];
    return true;
}

bool via_custom_value_command_kb(const uint8_t *request, uint8_t *response) {
#ifdef NIZKOTENO_LANGUAGE_MODEL
    extern bool nizkoteno_model_via(const uint8_t *, uint8_t *);
    if (nizkoteno_model_via(request, response))
        return true;
#endif
    if (request[1] == RGB_TEST_CHANNEL)
        return rgb_test_command(request, response);
    if (request[1] != LIGHTING_CHANNEL)
        return false;
    if (request[0] == VIA_SAVE)
        return true; // Lighting starts off on every boot.

    unsigned id = request[2];
    if (id == 0 || id > RGB_VALUE_COUNT + RGB_NUM * VALUES_PER_LED)
        return false;

    bool is_rgb = id <= RGB_VALUE_COUNT;
    unsigned offset = is_rgb ? id - 1 : id - RGB_VALUE_COUNT - 1;
    unsigned index = offset / VALUES_PER_LED;
    unsigned field = offset % VALUES_PER_LED;
    Pixel *pixel = &pixels[index];
    uint8_t *rgb[] = {&pixel->red, &pixel->green, &pixel->blue};
    uint8_t *controls[] = {&pixel->enabled, &pixel->source, &pixel->hue};
    uint8_t *value = is_rgb ? rgb[field] : controls[field];
    bool is_color = !is_rgb && field == 2;

    if (request[0] == VIA_GET) {
        response[3] = *value;
        if (is_color)
            response[4] = pixel->saturation;
        return true;
    }
    if (request[0] != VIA_SET)
        return false;

    *value = request[3];
    if (is_color)
        pixel->saturation = request[4];
    render_pixel(index);
    return true;
}
