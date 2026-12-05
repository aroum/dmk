#include "FreeRTOS.h"
#include "hal_i2c.h"
#include "semphr.h"
#include "task.h"

#if defined(configUSE_MUTEXES) && !configUSE_MUTEXES
#error "I2C requires FreeRTOS mutex support"
#endif

__attribute__((weak)) bool i2c_backend_init(pin_t sda, pin_t scl, uint32_t freq_hz) {
    (void)sda;
    (void)scl;
    (void)freq_hz;
    return true;
}
__attribute__((weak)) bool i2c_backend_write(uint8_t addr, const uint8_t *data, size_t len) {
    (void)addr;
    (void)data;
    (void)len;
    return true;
}
__attribute__((weak)) bool i2c_backend_read(uint8_t addr, uint8_t *data, size_t len) {
    (void)addr;
    (void)data;
    (void)len;
    return true;
}
__attribute__((weak)) bool i2c_backend_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, size_t len) {
    (void)addr;
    (void)reg;
    (void)data;
    (void)len;
    return true;
}
__attribute__((weak)) bool i2c_backend_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len) {
    (void)addr;
    (void)reg;
    (void)data;
    (void)len;
    return true;
}

static StaticSemaphore_t s_i2c_mutex_storage;
static SemaphoreHandle_t s_i2c_mutex;
static bool s_i2c_configured;
static pin_t s_i2c_sda, s_i2c_scl;
static uint32_t s_i2c_freq;

static bool i2c_lock(void) {
    if (xTaskGetSchedulerState() == taskSCHEDULER_NOT_STARTED)
        return true;
    return s_i2c_mutex && xSemaphoreTake(s_i2c_mutex, portMAX_DELAY) == pdTRUE;
}
static void i2c_unlock(void) {
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
        xSemaphoreGive(s_i2c_mutex);
}

bool hal_i2c_init(pin_t sda, pin_t scl, uint32_t freq_hz) {
    if (!s_i2c_mutex) {
        if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
            taskENTER_CRITICAL();
        if (!s_i2c_mutex)
            s_i2c_mutex = xSemaphoreCreateMutexStatic(&s_i2c_mutex_storage);
        if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
            taskEXIT_CRITICAL();
    }
    if (!s_i2c_mutex || !i2c_lock())
        return false;
    uint32_t freq = freq_hz ? freq_hz : HAL_I2C_FREQ_STANDARD;
    bool ok;
    if (s_i2c_configured) {
        ok = s_i2c_sda == sda && s_i2c_scl == scl && s_i2c_freq == freq;
    } else {
        ok = i2c_backend_init(sda, scl, freq);
        if (ok) {
            s_i2c_configured = true;
            s_i2c_sda = sda;
            s_i2c_scl = scl;
            s_i2c_freq = freq;
        }
    }
    i2c_unlock();
    return ok;
}

bool hal_i2c_write(uint8_t addr, const uint8_t *data, size_t len) {
    if (!i2c_lock())
        return false;
    bool ok = s_i2c_configured && i2c_backend_write(addr, data, len);
    i2c_unlock();
    return ok;
}
bool hal_i2c_read(uint8_t addr, uint8_t *data, size_t len) {
    if (!i2c_lock())
        return false;
    bool ok = s_i2c_configured && i2c_backend_read(addr, data, len);
    i2c_unlock();
    return ok;
}
bool hal_i2c_write_reg(uint8_t addr, uint8_t reg, const uint8_t *data, size_t len) {
    if (!i2c_lock())
        return false;
    bool ok = s_i2c_configured && i2c_backend_write_reg(addr, reg, data, len);
    i2c_unlock();
    return ok;
}
bool hal_i2c_read_reg(uint8_t addr, uint8_t reg, uint8_t *data, size_t len) {
    if (!i2c_lock())
        return false;
    bool ok = s_i2c_configured && i2c_backend_read_reg(addr, reg, data, len);
    i2c_unlock();
    return ok;
}
