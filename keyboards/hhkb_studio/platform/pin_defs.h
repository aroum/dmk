#pragma once

#include <stdint.h>

typedef uint8_t pin_t;

#define STUDIO_PIN_A(n) ((pin_t)(n))
#define STUDIO_PIN_B(n) ((pin_t)(16 + (n)))
#define STUDIO_PIN_C(n) ((pin_t)(32 + (n)))
