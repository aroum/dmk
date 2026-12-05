#include "hal_i2c.h"
#include "nrf_delay.h"
#include "nrf_gpio.h"
#include "nrf_twim.h"
#include <string.h>

static bool s_twim_inited = false;
static uint8_t s_twim_ram_buf[64];

static bool twim_wait_stopped(void) {
    uint32_t timeout = 50000;
    while (!nrf_twim_event_check(NRF_TWIM0, NRF_TWIM_EVENT_STOPPED) &&
           !nrf_twim_event_check(NRF_TWIM0, NRF_TWIM_EVENT_ERROR) && --timeout) {
        nrf_delay_us(1);
    }
    bool error = nrf_twim_event_check(NRF_TWIM0, NRF_TWIM_EVENT_ERROR) || (timeout == 0);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_STOPPED);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_ERROR);
    if (error) {
        nrf_twim_errorsrc_get_and_clear(NRF_TWIM0);
        return false;
    }
    return true;
}

bool i2c_backend_init(pin_t sda, pin_t scl, uint32_t freq_hz) {
    nrf_twim_disable(NRF_TWIM0);
    nrf_twim_pins_set(NRF_TWIM0, scl, sda);

    nrf_twim_frequency_t freq = NRF_TWIM_FREQ_100K;
    if (freq_hz >= 400000U) {
        freq = NRF_TWIM_FREQ_400K;
    } else if (freq_hz >= 250000U) {
        freq = NRF_TWIM_FREQ_250K;
    }
    nrf_twim_frequency_set(NRF_TWIM0, freq);
    nrf_twim_enable(NRF_TWIM0);
    s_twim_inited = true;
    return true;
}

bool i2c_backend_write(uint8_t addr, const uint8_t *data, size_t len) {
    if (!s_twim_inited || !data || len == 0)
        return false;
    if (len > sizeof(s_twim_ram_buf))
        return false;
    if (data != s_twim_ram_buf)
        memcpy(s_twim_ram_buf, data, len);

    nrf_twim_address_set(NRF_TWIM0, addr);
    nrf_twim_tx_buffer_set(NRF_TWIM0, s_twim_ram_buf, len);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_STOPPED);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_ERROR);
    nrf_twim_shorts_set(NRF_TWIM0, NRF_TWIM_SHORT_LASTTX_STOP_MASK);
    nrf_twim_task_trigger(NRF_TWIM0, NRF_TWIM_TASK_STARTTX);

    if (!twim_wait_stopped())
        return false;
    return (nrf_twim_txd_amount_get(NRF_TWIM0) == len);
}

bool i2c_backend_read(uint8_t addr, uint8_t *data, size_t len) {
    if (!s_twim_inited || !data || len == 0)
        return false;
    nrf_twim_address_set(NRF_TWIM0, addr);
    nrf_twim_rx_buffer_set(NRF_TWIM0, data, len);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_STOPPED);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_ERROR);
    nrf_twim_shorts_set(NRF_TWIM0, NRF_TWIM_SHORT_LASTRX_STOP_MASK);
    nrf_twim_task_trigger(NRF_TWIM0, NRF_TWIM_TASK_STARTRX);

    if (!twim_wait_stopped())
        return false;
    return (nrf_twim_rxd_amount_get(NRF_TWIM0) == len);
}

bool i2c_backend_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, size_t len) {
    if (len + 1 > sizeof(s_twim_ram_buf))
        return false;
    s_twim_ram_buf[0] = reg;
    if (len > 0 && data) {
        memcpy(&s_twim_ram_buf[1], data, len);
    }
    return i2c_backend_write(addr, s_twim_ram_buf, len + 1);
}

bool i2c_backend_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len) {
    if (!s_twim_inited || !data || len == 0)
        return false;
    s_twim_ram_buf[0] = reg;

    nrf_twim_address_set(NRF_TWIM0, addr);
    nrf_twim_tx_buffer_set(NRF_TWIM0, s_twim_ram_buf, 1);
    nrf_twim_rx_buffer_set(NRF_TWIM0, data, len);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_STOPPED);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_ERROR);
    nrf_twim_event_clear(NRF_TWIM0, NRF_TWIM_EVENT_LASTTX);
    nrf_twim_shorts_set(NRF_TWIM0, NRF_TWIM_SHORT_LASTTX_STARTRX_MASK | NRF_TWIM_SHORT_LASTRX_STOP_MASK);
    nrf_twim_task_trigger(NRF_TWIM0, NRF_TWIM_TASK_STARTTX);

    if (!twim_wait_stopped())
        return false;
    return (nrf_twim_rxd_amount_get(NRF_TWIM0) == len);
}
