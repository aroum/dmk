**Язык / Language:** [Русский](README_ru.md) | [English](README.md)

# Платформа Nordic nRF52840

Поддержка микроконтроллера **nRF52840** (ARM Cortex-M4F с FPU, `FLOAT_ABI_HARD`) в DMK Firmware для плат с разметкой памяти Adafruit UF2 Bootloader + SoftDevice S140 (`ORIGIN = 0x26000`).

## Особенности

- **Архитектура**: ARM Cortex-M4F (порт FreeRTOS `GCC/ARM_CM4F`).
- **Разметка Flash** (`nrf52840_uf2.ld`, `vial_storage.c`):
  - Область SoftDevice / MBR: `0x00000000 – 0x00026000`
  - Область приложения: с `0x00026000` (`LENGTH = 0xda000`, верхние страницы `0x000F4000 – 0x00100000` заняты загрузчиком и его настройками)
  - Хранилище Vial / RGB: 1 страница Flash (4 КБ) по адресу `0x000EE000` через `nrf_nvmc`
- **USB-контроллер**: встроенный USB 2.0 Full Speed на базе TinyUSB (`dcd_nrf5x.c`).
- **Периферия**: аппаратный `SPIM` для WS2812 RGB (`ws2812_spi.c`), `I2C` (`i2c_backend.c`), `SPI` (`spi_backend.c`), `UARTE` (`HW_HALF_DUPLEX` open-drain `S0D1` или `HW_FULL_DUPLEX`) и программный `SOFT` для сплита (`split.c`).
- **Политика BLE**: фокус на проводном USB; встроенный BLE-стек в ядро DMK не входит.

## Сборка и прошивка

```bash
# Сборка HEX, BIN и UF2 (семейство UF2 0xada52840)
./build_all.sh -b corne --mcu nrf52840 -c

# Прошивка по USB (adafruit-nrfutil / UF2)
./build_all.sh -b corne --mcu nrf52840 -cu --nrf-port auto
```

Вход в загрузчик: двойное нажатие Reset (или кейкод `K_BOOT` из раскладки).
