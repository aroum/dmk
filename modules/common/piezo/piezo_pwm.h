#ifndef DMK_PIEZO_PWM_H
#define DMK_PIEZO_PWM_H

#include "config.h"
#include <stdint.h>

#ifndef PIEZO_DUTY_PERCENT
#define PIEZO_DUTY_PERCENT 50
#endif

_Static_assert(PIEZO_DUTY_PERCENT > 0 && PIEZO_DUTY_PERCENT <= 50, "Piezo duty must be 1–50 percent");

static inline uint32_t piezo_pwm_level(uint32_t period, uint8_t velocity) {
    uint32_t level = (period * PIEZO_DUTY_PERCENT * velocity + 6350) / 12700;
    return level ? level : 1;
}

void piezo_pwm_init(void);
// A frequency of zero drives the output low.
void piezo_pwm_set(uint64_t frequency_microhz, uint8_t velocity);

#endif
