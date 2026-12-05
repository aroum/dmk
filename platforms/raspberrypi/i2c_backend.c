#include "hal_i2c.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include <string.h>

static i2c_inst_t *s_i2c = NULL;

bool i2c_backend_init(pin_t sda, pin_t scl, uint32_t freq_hz) {
    s_i2c = ((sda >> 1) & 1) ? i2c1 : i2c0;
    i2c_init(s_i2c, freq_hz ? freq_hz : HAL_I2C_FREQ_STANDARD);
    gpio_set_function(sda, GPIO_FUNC_I2C);
    gpio_set_function(scl, GPIO_FUNC_I2C);
    gpio_pull_up(sda);
    gpio_pull_up(scl);
    return true;
}

bool i2c_backend_write(uint8_t addr, const uint8_t *data, size_t len) {
    if (!s_i2c || !data || len == 0)
        return false;
    int res = i2c_write_blocking(s_i2c, addr, data, len, false);
    return (res == (int)len);
}

bool i2c_backend_read(uint8_t addr, uint8_t *data, size_t len) {
    if (!s_i2c || !data || len == 0)
        return false;
    int res = i2c_read_blocking(s_i2c, addr, data, len, false);
    return (res == (int)len);
}

bool i2c_backend_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, size_t len) {
    if (!s_i2c)
        return false;
    if (len == 0 || !data) {
        return i2c_backend_write(addr, &reg, 1);
    }
    uint8_t buf[32];
    if (len + 1 <= sizeof(buf)) {
        buf[0] = reg;
        memcpy(&buf[1], data, len);
        int res = i2c_write_blocking(s_i2c, addr, buf, len + 1, false);
        return (res == (int)(len + 1));
    }
    int res = i2c_write_blocking(s_i2c, addr, &reg, 1, true);
    if (res != 1)
        return false;
    res = i2c_write_blocking(s_i2c, addr, data, len, false);
    return (res == (int)len);
}

bool i2c_backend_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len) {
    if (!s_i2c || !data || len == 0)
        return false;
    int res = i2c_write_blocking(s_i2c, addr, &reg, 1, true);
    if (res != 1)
        return false;
    res = i2c_read_blocking(s_i2c, addr, data, len, false);
    return (res == (int)len);
}
