**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

# Shared STM32 Keyboard Module (`stm32_common`)

Shared STM32 HAL, FreeRTOS Cortex-M0 port, and TinyUSB configuration reused by external-platform STM32 keyboards (`hhkb_pro` on STM32L072 and `le_capybara` on STM32F072).

## Contents

- `drivers/gpio.c` — Shared STM32 HAL GPIO wrapper (`hal_gpio_*`) and `platform_system_reset()`.
- `freertos_port/port.c`, `freertos_port/portmacro.h` — Shared ARM Cortex-M0 FreeRTOS port.
- `include/dmk_platform_gpio.h` — Unified `pin_t` encoding and STM32 port/pin macros (`PA0`..`PD2`, etc.).
- `include/tusb_config.h` — TinyUSB device configuration shared across the STM32 keyboard targets.

Keyboard-specific `modules/stm32/platform.cmake` files include these sources and headers directly alongside their MCU family HAL (`stm32l0xx_hal_driver` or `stm32f0xx_hal_driver`).
