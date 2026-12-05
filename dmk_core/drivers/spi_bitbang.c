#include "hal_gpio.h"
#include "hal_spi.h"

static pin_t s_sck = 0xFF;
static pin_t s_mosi = 0xFF;
static pin_t s_miso = 0xFF;
static uint8_t s_mode = 0;
static uint32_t s_spi_dly_us = 1;

bool spi_backend_init(pin_t sck, pin_t mosi, pin_t miso, uint32_t freq_hz, uint8_t mode) {
    s_sck = sck;
    s_mosi = mosi;
    s_miso = miso;
    s_mode = mode;
    (void)freq_hz;

    hal_gpio_init(sck);
    hal_gpio_set_dir(sck, true);
    bool cpol = (mode == HAL_SPI_MODE_2 || mode == HAL_SPI_MODE_3);
    hal_gpio_put(sck, cpol);

    if (mosi != 0xFF && mosi != 255) {
        hal_gpio_init(mosi);
        hal_gpio_set_dir(mosi, true);
        hal_gpio_put(mosi, false);
    }
    if (miso != 0xFF && miso != 255) {
        hal_gpio_init(miso);
        hal_gpio_set_dir(miso, false);
        hal_gpio_pull_up(miso);
    }
    return true;
}

bool spi_backend_transfer(const uint8_t *tx, uint8_t *rx, size_t len) {
    if (s_sck == 0xFF || len == 0)
        return false;
    bool cpol = (s_mode == HAL_SPI_MODE_2 || s_mode == HAL_SPI_MODE_3);
    bool cpha = (s_mode == HAL_SPI_MODE_1 || s_mode == HAL_SPI_MODE_3);

    for (size_t i = 0; i < len; i++) {
        uint8_t txb = tx ? tx[i] : 0xFF;
        uint8_t rxb = 0;

        for (int bit = 7; bit >= 0; bit--) {
            bool out_bit = (txb >> bit) & 1;

            if (!cpha) {
                if (s_mosi != 0xFF && s_mosi != 255)
                    hal_gpio_put(s_mosi, out_bit);
                hal_sleep_us(s_spi_dly_us);
                hal_gpio_put(s_sck, !cpol);
                hal_sleep_us(s_spi_dly_us);
                if (s_miso != 0xFF && s_miso != 255 && hal_gpio_get(s_miso)) {
                    rxb |= (1 << bit);
                }
                hal_gpio_put(s_sck, cpol);
            } else {
                hal_gpio_put(s_sck, !cpol);
                if (s_mosi != 0xFF && s_mosi != 255)
                    hal_gpio_put(s_mosi, out_bit);
                hal_sleep_us(s_spi_dly_us);
                hal_gpio_put(s_sck, cpol);
                hal_sleep_us(s_spi_dly_us);
                if (s_miso != 0xFF && s_miso != 255 && hal_gpio_get(s_miso)) {
                    rxb |= (1 << bit);
                }
            }
        }
        if (rx)
            rx[i] = rxb;
    }
    return true;
}

bool spi_backend_write(const uint8_t *tx, size_t len) {
    return spi_backend_transfer(tx, NULL, len);
}

bool spi_backend_read(uint8_t rx_fill, uint8_t *rx, size_t len) {
    (void)rx_fill;
    return spi_backend_transfer(NULL, rx, len);
}
