#include "piezo_pwm.h"

#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"

static unsigned slice;
static unsigned channel;

void piezo_pwm_init(void) {
    slice = pwm_gpio_to_slice_num(PIEZO_PIN);
    channel = pwm_gpio_to_channel(PIEZO_PIN);
    pwm_config config = pwm_get_default_config();
    pwm_init(slice, &config, false);
    gpio_set_function(PIEZO_PIN, GPIO_FUNC_PWM);
}

void piezo_pwm_set(uint64_t frequency_microhz, uint8_t velocity) {
    pwm_config config = pwm_get_default_config();
    if (!frequency_microhz) {
        pwm_init(slice, &config, false);
        return;
    }

    uint32_t cycles = (clock_get_hz(clk_sys) * UINT64_C(1000000) + frequency_microhz / 2) / frequency_microhz;
    // Up/down counting doubles the available period for low notes at higher clock speeds.
    bool phase_correct = cycles > 255u * 65535u;
    if (phase_correct)
        cycles = (cycles + 1) / 2;
    uint32_t divider = (cycles + 65534) / 65535;
    uint32_t period = (cycles + divider / 2) / divider;

    pwm_config_set_clkdiv_int(&config, divider);
    pwm_config_set_phase_correct(&config, phase_correct);
    pwm_config_set_wrap(&config, period - !phase_correct);
    pwm_init(slice, &config, false);
    pwm_set_chan_level(slice, channel, piezo_pwm_level(period, velocity));
    pwm_set_enabled(slice, true);
}
