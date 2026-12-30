#include "layer_leds.h"
#include <assert.h>

static const pin_t active_high_pins[] = {1, 4};
static const pin_t active_low_pins[] = {2, 5};
LAYER_LEDS_DEFINE(high_leds, active_high_pins, false)
LAYER_LEDS_DEFINE(low_leds, active_low_pins, true)

static bool initialized[6];
static bool output[6];
static bool levels[6];
static unsigned writes;

void hal_gpio_init(pin_t pin) {
    initialized[pin] = true;
}

void hal_gpio_set_dir(pin_t pin, bool is_output) {
    assert(initialized[pin]);
    output[pin] = is_output;
}

void hal_gpio_put(pin_t pin, bool level) {
    assert(output[pin]);
    levels[pin] = level;
    ++writes;
}

int main(void) {
    high_leds_init();
    low_leds_init();
    assert(levels[1] && !levels[4]);
    assert(!levels[2] && levels[5]);

    high_leds_select(1);
    assert(!levels[1] && levels[4] && !levels[2]);

    high_leds_set_blanked(true);
    low_leds_set_blanked(true);
    assert(!levels[1] && !levels[4] && levels[2] && levels[5]);
    unsigned before = writes;
    high_leds_set_blanked(true);
    low_leds_set_blanked(true);
    assert(writes == before);

    high_leds_select(0);
    low_leds_select(1);
    assert(!levels[1] && !levels[4] && levels[2] && levels[5]);
    high_leds_set_blanked(false);
    low_leds_set_blanked(false);
    assert(levels[1] && !levels[4] && levels[2] && !levels[5]);

    high_leds_select(255);
    low_leds_select(255);
    assert(!levels[1] && !levels[4] && levels[2] && levels[5]);
}
