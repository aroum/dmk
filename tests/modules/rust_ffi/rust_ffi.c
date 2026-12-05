#include "hal_i2c.h"

_Static_assert(sizeof(pin_t) == 1, "Rust bindings expect an 8-bit pin_t");
