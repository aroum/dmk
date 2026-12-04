#include "hal_spi.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"

static spi_inst_t *s_spi = NULL;

bool spi_backend_init(pin_t sck, pin_t mosi, pin_t miso, uint32_t freq_hz, uint8_t mode) {
    s_spi = ((sck >> 3) & 1) ? spi1 : spi0;
    spi_init(s_spi, freq_hz ? freq_hz : HAL_SPI_FREQ_4MHZ);

    spi_cpol_t cpol = (mode == HAL_SPI_MODE_2 || mode == HAL_SPI_MODE_3) ? SPI_CPOL_1 : SPI_CPOL_0;
    spi_cpha_t cpha = (mode == HAL_SPI_MODE_1 || mode == HAL_SPI_MODE_3) ? SPI_CPHA_1 : SPI_CPHA_0;
    spi_set_format(s_spi, 8, cpol, cpha, SPI_MSB_FIRST);

    gpio_set_function(sck, GPIO_FUNC_SPI);
    if (mosi != 0xFF && mosi != 255) {
        gpio_set_function(mosi, GPIO_FUNC_SPI);
    }
    if (miso != 0xFF && miso != 255) {
        gpio_set_function(miso, GPIO_FUNC_SPI);
    }
    return true;
}

bool spi_backend_write(const uint8_t *tx, size_t len) {
    if (!s_spi || !tx || len == 0)
        return false;
    int res = spi_write_blocking(s_spi, tx, len);
    return (res == (int)len);
}

bool spi_backend_read(uint8_t rx_fill, uint8_t *rx, size_t len) {
    if (!s_spi || !rx || len == 0)
        return false;
    int res = spi_read_blocking(s_spi, rx_fill, rx, len);
    return (res == (int)len);
}

bool spi_backend_transfer(const uint8_t *tx, uint8_t *rx, size_t len) {
    if (!s_spi || len == 0)
        return false;
    if (tx && rx) {
        int res = spi_write_read_blocking(s_spi, tx, rx, len);
        return (res == (int)len);
    } else if (tx) {
        return spi_backend_write(tx, len);
    } else if (rx) {
        return spi_backend_read(0x00, rx, len);
    }
    return false;
}
