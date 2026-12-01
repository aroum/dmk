#include <assert.h>
#include <string.h>

#include "hal_i2c.h"
#include "hal_spi.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/spi.h"
#include "semphr.h"

static i2c_inst_t i2c_buses[2];
static spi_inst_t spi_buses[2];
i2c_inst_t *i2c0 = &i2c_buses[0], *i2c1 = &i2c_buses[1];
spi_inst_t *spi0 = &spi_buses[0], *spi1 = &spi_buses[1];
static unsigned i2c_initializations, spi_initializations, i2c_phase, spi_calls;
static bool nack, deny_lock;

SemaphoreHandle_t xSemaphoreCreateMutexStatic(StaticSemaphore_t *storage) { return storage; }
SemaphoreHandle_t xSemaphoreCreateRecursiveMutexStatic(StaticSemaphore_t *storage) { return storage; }

BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t mutex, TickType_t wait) {
    assert(wait == portMAX_DELAY);
    if (deny_lock)
        return pdFALSE;
    ++*(StaticSemaphore_t *)mutex;
    return pdTRUE;
}
BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t mutex) {
    assert(*(StaticSemaphore_t *)mutex > 0);
    --*(StaticSemaphore_t *)mutex;
    return pdTRUE;
}
BaseType_t xSemaphoreTake(SemaphoreHandle_t mutex, TickType_t wait) {
    assert(*(StaticSemaphore_t *)mutex == 0);
    return xSemaphoreTakeRecursive(mutex, wait);
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t mutex) { return xSemaphoreGiveRecursive(mutex); }

void gpio_set_function(unsigned pin, unsigned fn) {
    assert(pin < 32 && (fn == GPIO_FUNC_I2C || fn == GPIO_FUNC_SPI));
}
void gpio_pull_up(unsigned pin) { assert(pin == 2 || pin == 3); }

unsigned i2c_init(i2c_inst_t *bus, unsigned freq) {
    assert(bus == i2c1 && freq == HAL_I2C_FREQ_STANDARD);
    ++i2c_initializations;
    return freq;
}
int i2c_write_blocking(i2c_inst_t *bus, uint8_t addr, const uint8_t *data, size_t len, bool no_stop) {
    assert(bus == i2c1 && addr == 0x68 && no_stop && len == 1 && *data == 0x12);
    assert(i2c_phase == 0);
    if (nack)
        return -1;
    i2c_phase = 1;
    return 1;
}
int i2c_read_blocking(i2c_inst_t *bus, uint8_t addr, uint8_t *data, size_t len, bool no_stop) {
    assert(bus == i2c1 && addr == 0x68 && !no_stop && i2c_phase == 1);
    i2c_phase = 2;
    memset(data, 0x42, len);
    return (int)len;
}

unsigned spi_init(spi_inst_t *bus, unsigned freq) {
    assert(bus == spi1 && freq == HAL_SPI_FREQ_4MHZ);
    ++spi_initializations;
    return freq;
}
void spi_set_format(spi_inst_t *bus, unsigned bits, spi_cpol_t polarity, spi_cpha_t phase, unsigned order) {
    assert(bus == spi1 && bits == 8 && polarity == SPI_CPOL_1 && phase == SPI_CPHA_1 && order == SPI_MSB_FIRST);
}
int spi_write_blocking(spi_inst_t *bus, const uint8_t *data, size_t len) {
    assert(bus == spi1 && data && len);
    ++spi_calls;
    return (int)len;
}
int spi_read_blocking(spi_inst_t *bus, uint8_t fill, uint8_t *data, size_t len) {
    assert(bus == spi1);
    ++spi_calls;
    memset(data, fill, len);
    return (int)len;
}
int spi_write_read_blocking(spi_inst_t *bus, const uint8_t *tx, uint8_t *rx, size_t len) {
    assert(bus == spi1);
    ++spi_calls;
    memcpy(rx, tx, len);
    return (int)len;
}

int main(void) {
    uint8_t value = 0;
    assert(!hal_i2c_read_reg(0x68, 0x12, &value, 1));
    assert(hal_i2c_init(2, 3, 0));
    assert(hal_i2c_init(2, 3, HAL_I2C_FREQ_STANDARD) && i2c_initializations == 1);
    assert(!hal_i2c_init(4, 5, 0));
    assert(hal_i2c_read_reg(0x68, 0x12, &value, 1) && i2c_phase == 2 && value == 0x42);
    i2c_phase = 0;
    nack = true;
    assert(!hal_i2c_read_reg(0x68, 0x12, &value, 1) && i2c_phase == 0);

    assert(!hal_spi_acquire());
    assert(hal_spi_init(10, 11, 12, 0, HAL_SPI_MODE_3));
    assert(hal_spi_init(10, 11, 12, HAL_SPI_FREQ_4MHZ, HAL_SPI_MODE_3) && spi_initializations == 1);
    assert(!hal_spi_init(10, 11, 12, 0, HAL_SPI_MODE_0));
    assert(hal_spi_acquire());
    const uint8_t output = 0xA5;
    assert(hal_spi_transfer(&output, &value, 1) && value == output && spi_calls == 1);
    assert(hal_spi_read(0xFF, &value, 1) && value == 0xFF && spi_calls == 2);
    hal_spi_release();

    deny_lock = true;
    assert(!hal_spi_write(&output, 1) && spi_calls == 2);
    assert(!hal_i2c_read_reg(0x68, 0x12, &value, 1) && i2c_phase == 0);
    deny_lock = false;
    nack = false;
    assert(hal_i2c_read_reg(0x68, 0x12, &value, 1) && i2c_phase == 2);
}
