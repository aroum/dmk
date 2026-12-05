#include "hal_gpio.h"
#include "hal_i2c.h"

static pin_t s_bb_sda = 0xFF;
static pin_t s_bb_scl = 0xFF;
static uint32_t s_bb_delay_us = 4; // ~100kHz standard mode

static inline void i2c_bb_scl_hi(void) {
    hal_gpio_set_dir(s_bb_scl, false);
    hal_sleep_us(s_bb_delay_us);
}

static inline void i2c_bb_scl_lo(void) {
    hal_gpio_put(s_bb_scl, false);
    hal_gpio_set_dir(s_bb_scl, true);
    hal_sleep_us(s_bb_delay_us);
}

static inline void i2c_bb_sda_hi(void) {
    hal_gpio_set_dir(s_bb_sda, false);
    hal_sleep_us(s_bb_delay_us);
}

static inline void i2c_bb_sda_lo(void) {
    hal_gpio_put(s_bb_sda, false);
    hal_gpio_set_dir(s_bb_sda, true);
    hal_sleep_us(s_bb_delay_us);
}

static inline bool i2c_bb_sda_read(void) {
    return hal_gpio_get(s_bb_sda);
}

static void i2c_bb_start(void) {
    i2c_bb_sda_hi();
    i2c_bb_scl_hi();
    i2c_bb_sda_lo();
    i2c_bb_scl_lo();
}

static void i2c_bb_stop(void) {
    i2c_bb_sda_lo();
    i2c_bb_scl_hi();
    i2c_bb_sda_hi();
}

static bool i2c_bb_write_byte(uint8_t byte) {
    for (int i = 7; i >= 0; i--) {
        if ((byte >> i) & 1) {
            i2c_bb_sda_hi();
        } else {
            i2c_bb_sda_lo();
        }
        i2c_bb_scl_hi();
        i2c_bb_scl_lo();
    }
    i2c_bb_sda_hi();
    i2c_bb_scl_hi();
    bool ack = !i2c_bb_sda_read();
    i2c_bb_scl_lo();
    return ack;
}

static uint8_t i2c_bb_read_byte(bool send_ack) {
    uint8_t byte = 0;
    i2c_bb_sda_hi();
    for (int i = 7; i >= 0; i--) {
        i2c_bb_scl_hi();
        if (i2c_bb_sda_read()) {
            byte |= (1 << i);
        }
        i2c_bb_scl_lo();
    }
    if (send_ack) {
        i2c_bb_sda_lo();
    } else {
        i2c_bb_sda_hi();
    }
    i2c_bb_scl_hi();
    i2c_bb_scl_lo();
    i2c_bb_sda_hi();
    return byte;
}

static bool i2c_bb_send(const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        if (!i2c_bb_write_byte(data[i])) {
            i2c_bb_stop();
            return false;
        }
    }
    i2c_bb_stop();
    return true;
}

static bool i2c_bb_receive(uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        bool ack = (i + 1 < len);
        data[i] = i2c_bb_read_byte(ack);
    }
    i2c_bb_stop();
    return true;
}

bool i2c_backend_init(pin_t sda, pin_t scl, uint32_t freq_hz) {
    s_bb_sda = sda;
    s_bb_scl = scl;
    s_bb_delay_us = (freq_hz >= 400000U) ? 1 : 4;

    hal_gpio_init(sda);
    hal_gpio_init(scl);
    hal_gpio_pull_up(sda);
    hal_gpio_pull_up(scl);
    i2c_bb_sda_hi();
    i2c_bb_scl_hi();
    return true;
}

bool i2c_backend_write(uint8_t addr, const uint8_t *data, size_t len) {
    if (s_bb_sda == 0xFF || !data || len == 0)
        return false;
    i2c_bb_start();
    if (!i2c_bb_write_byte((addr << 1) | 0)) {
        i2c_bb_stop();
        return false;
    }
    return i2c_bb_send(data, len);
}

bool i2c_backend_read(uint8_t addr, uint8_t *data, size_t len) {
    if (s_bb_sda == 0xFF || !data || len == 0)
        return false;
    i2c_bb_start();
    if (!i2c_bb_write_byte((addr << 1) | 1)) {
        i2c_bb_stop();
        return false;
    }
    return i2c_bb_receive(data, len);
}

bool i2c_backend_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, size_t len) {
    if (s_bb_sda == 0xFF)
        return false;
    i2c_bb_start();
    if (!i2c_bb_write_byte((addr << 1) | 0)) {
        i2c_bb_stop();
        return false;
    }
    if (!i2c_bb_write_byte(reg)) {
        i2c_bb_stop();
        return false;
    }
    return i2c_bb_send(data, len);
}

bool i2c_backend_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len) {
    if (s_bb_sda == 0xFF || !data || len == 0)
        return false;
    i2c_bb_start();
    if (!i2c_bb_write_byte((addr << 1) | 0)) {
        i2c_bb_stop();
        return false;
    }
    if (!i2c_bb_write_byte(reg)) {
        i2c_bb_stop();
        return false;
    }
    i2c_bb_start();
    if (!i2c_bb_write_byte((addr << 1) | 1)) {
        i2c_bb_stop();
        return false;
    }
    return i2c_bb_receive(data, len);
}
