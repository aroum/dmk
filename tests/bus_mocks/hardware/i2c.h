#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { unsigned id; } i2c_inst_t;
extern i2c_inst_t *i2c0, *i2c1;
unsigned i2c_init(i2c_inst_t *bus, unsigned freq);
int i2c_write_blocking(i2c_inst_t *bus, uint8_t addr, const uint8_t *data, size_t len, bool no_stop);
int i2c_read_blocking(i2c_inst_t *bus, uint8_t addr, uint8_t *data, size_t len, bool no_stop);
