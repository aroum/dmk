**Язык / Language:** [Русский](README_ru.md) | [English](README.md)

# Общий модуль STM32 для клавиатур (`stm32_common`)

Общая реализация GPIO HAL, порта FreeRTOS Cortex-M0 и конфигурации TinyUSB, используемая клавиатурами на внешних платформах STM32 (`hhkb_pro` на STM32L072 и `le_capybara` на STM32F072).

## Содержимое

- `drivers/gpio.c` — общая обёртка STM32 HAL GPIO (`hal_gpio_*`) и `platform_system_reset()`.
- `freertos_port/port.c`, `freertos_port/portmacro.h` — общий порт FreeRTOS для ARM Cortex-M0.
- `include/dmk_platform_gpio.h` — единое кодирование `pin_t` и макросы пинов (`PA0`..`PD2` и т.д.).
- `include/tusb_config.h` — конфигурация USB-устройства TinyUSB для STM32-клавиатур.

Платформенные файлы `modules/stm32/platform.cmake` конкретных клавиатур подключают эти исходники и заголовки напрямую вместе со своей веткой HAL (`stm32l0xx_hal_driver` или `stm32f0xx_hal_driver`).
