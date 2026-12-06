**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

# Nordic nRF52840 Platform

Support for the **nRF52840** (ARM Cortex-M4F with FPU, `FLOAT_ABI_HARD`) microcontroller in DMK Firmware, targeting boards with the Adafruit UF2 Bootloader + SoftDevice S140 memory layout (`ORIGIN = 0x26000`).

## Features

- **Architecture**: ARM Cortex-M4F (`GCC/ARM_CM4F` FreeRTOS port).
- **Flash Layout** (`nrf52840_uf2.ld`, `vial_storage.c`):
  - SoftDevice / MBR region: `0x00000000 – 0x00026000`
  - Application region: `0x00026000 – 0x00100000` (`LENGTH = 0xda000`, SoftDevice/UF2 bootloader occupy upper pages `0x000F4000 – 0x00100000`)
  - Vial / RGB persistent storage: 1 Flash page (4 KB) at `0x000EE000` via `nrf_nvmc`
- **USB Controller**: Native USB 2.0 Full Speed via TinyUSB (`dcd_nrf5x.c`).
- **Peripherals**: Hardware `SPIM` for WS2812 RGB (`ws2812_spi.c`), `I2C` (`i2c_backend.c`), `SPI` (`spi_backend.c`), `UARTE` (`HW_HALF_DUPLEX` open-drain `S0D1` or `HW_FULL_DUPLEX`) and bit-bang `SOFT` split (`split.c`).
- **BLE Policy**: Wired USB focus; native BLE stack is not included in DMK core.

## Building & Flashing

```bash
# Build HEX, BIN, and UF2 (UF2 family 0xada52840)
./build_all.sh -b corne --mcu nrf52840 -c

# Flash via USB (adafruit-nrfutil / UF2)
./build_all.sh -b corne --mcu nrf52840 -cu --nrf-port auto
```

Enter DFU/UF2 bootloader mode by double-tapping Reset (or triggering `K_BOOT` from the keymap).
