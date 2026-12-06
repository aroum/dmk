**Язык / Language:** [Русский](README_ru.md) | [English](README.md)

# Платформа Raspberry Pi RP2040 / RP2350

Поддержка микроконтроллеров **RP2040** (ARM Cortex-M0+) и **RP2350** (ARM Cortex-M33, порт FreeRTOS `RP2350_ARM_NTZ/non_secure`) в DMK Firmware на базе `pico-sdk`.

## Особенности

- **Архитектуры**:
  - `rp2040`: ARM Cortex-M0+ (порт FreeRTOS `GCC/ARM_CM0`).
  - `rp2350`: ARM Cortex-M33 (порт FreeRTOS `RP2350_ARM_NTZ/non_secure`).
- **USB-контроллер**: встроенный USB 1.1 Full Speed на базе TinyUSB (`tinyusb_device`).
- **Подсистемы PIO** (`pio/`):
  - `WS2812.pio` / `ws2812.c`: вывод на адресные светодиоды WS2812 через PIO.
  - `split.pio` / `split.c`: однопроводной полудуплекс сплита на PIO (`HW_HALF_DUPLEX`), а также аппаратный UART (`HW_FULL_DUPLEX`) и программный bit-bang (`SOFT`).
- **Периферия**: аппаратные `ADC` (`hardware_adc`), `I2C` (`i2c_backend.c`), `SPI` (`spi_backend.c`).
- **Энергонезависимое хранилище** (`vial_storage.c`, `platform.cmake`):
  - Резервирует верхние **24 КиБ** Flash (`DMK_FLASH_RESERVED_SECTORS` секторов × 4096 Б: старый сектор Vial, сектор калибровки Hall и два 8-КиБ банка `flash_journal`). Линкерный `ASSERT` запрещает сборку при наложении кода на резерв.
  - Прошивка работает на одном ядре CPU (`configNUMBER_OF_CORES == 1`).

## Сборка и прошивка

```bash
# Сборка UF2 и ELF для RP2040
./build_all.sh -b corne --mcu rp2040 -c

# Сборка и прошивка по USB (picotool / BOOTSEL)
./build_all.sh -b corne --mcu rp2350 -cu
```

Вход в режим BOOTSEL: зажмите кнопку BOOTSEL при сбросе либо вызовите `K_BOOT` из раскладки.
