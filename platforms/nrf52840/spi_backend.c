#include "hal_spi.h"
#include "nrf_delay.h"
#include "nrf_gpio.h"
#include "nrf_spim.h"
#include <string.h>

static bool s_spim_inited = false;
static uint8_t s_spim_tx_buf[64];
static uint8_t s_spim_rx_buf[64];

bool spi_backend_init(pin_t sck, pin_t mosi, pin_t miso, uint32_t freq_hz, uint8_t mode) {
    nrf_spim_disable(NRF_SPIM2);
    uint32_t miso_pin = (miso != 0xFF && miso != 255) ? miso : NRF_SPIM_PIN_NOT_CONNECTED;
    uint32_t mosi_pin = (mosi != 0xFF && mosi != 255) ? mosi : NRF_SPIM_PIN_NOT_CONNECTED;
    nrf_spim_pins_set(NRF_SPIM2, sck, mosi_pin, miso_pin);

    nrf_spim_mode_t spim_mode;
    switch (mode) {
    case HAL_SPI_MODE_1:
        spim_mode = NRF_SPIM_MODE_1;
        break;
    case HAL_SPI_MODE_2:
        spim_mode = NRF_SPIM_MODE_2;
        break;
    case HAL_SPI_MODE_3:
        spim_mode = NRF_SPIM_MODE_3;
        break;
    default:
        spim_mode = NRF_SPIM_MODE_0;
        break;
    }
    nrf_spim_configure(NRF_SPIM2, spim_mode, NRF_SPIM_BIT_ORDER_MSB_FIRST);

    nrf_spim_frequency_t freq = NRF_SPIM_FREQ_4M;
    if (freq_hz >= 8000000U) {
        freq = NRF_SPIM_FREQ_8M;
    } else if (freq_hz >= 4000000U) {
        freq = NRF_SPIM_FREQ_4M;
    } else if (freq_hz >= 2000000U) {
        freq = NRF_SPIM_FREQ_2M;
    } else if (freq_hz >= 1000000U) {
        freq = NRF_SPIM_FREQ_1M;
    }
    nrf_spim_frequency_set(NRF_SPIM2, freq);
    nrf_spim_enable(NRF_SPIM2);
    s_spim_inited = true;
    return true;
}

bool spi_backend_transfer(const uint8_t *tx, uint8_t *rx, size_t len) {
    if (!s_spim_inited || len == 0)
        return false;
    if (len > sizeof(s_spim_tx_buf))
        return false;

    if (tx) {
        memcpy(s_spim_tx_buf, tx, len);
        nrf_spim_tx_buffer_set(NRF_SPIM2, s_spim_tx_buf, len);
    } else {
        memset(s_spim_tx_buf, 0, len);
        nrf_spim_tx_buffer_set(NRF_SPIM2, s_spim_tx_buf, len);
    }

    nrf_spim_rx_buffer_set(NRF_SPIM2, s_spim_rx_buf, len);
    nrf_spim_event_clear(NRF_SPIM2, NRF_SPIM_EVENT_END);
    nrf_spim_task_trigger(NRF_SPIM2, NRF_SPIM_TASK_START);

    uint32_t timeout = 50000;
    while (!nrf_spim_event_check(NRF_SPIM2, NRF_SPIM_EVENT_END) && --timeout) {
        nrf_delay_us(1);
    }
    nrf_spim_event_clear(NRF_SPIM2, NRF_SPIM_EVENT_END);

    if (timeout > 0 && rx) {
        memcpy(rx, s_spim_rx_buf, len);
    }
    return (timeout > 0);
}

bool spi_backend_write(const uint8_t *tx, size_t len) {
    return spi_backend_transfer(tx, NULL, len);
}

bool spi_backend_read(uint8_t rx_fill, uint8_t *rx, size_t len) {
    (void)rx_fill;
    return spi_backend_transfer(NULL, rx, len);
}
