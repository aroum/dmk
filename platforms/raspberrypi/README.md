**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

# Raspberry Pi RP2040 / RP2350 Platform

Support for **RP2040** (dual ARM Cortex-M0+) and **RP2350** (ARM Cortex-M33, non-secure FreeRTOS port `RP2350_ARM_NTZ/non_secure`) in DMK Firmware, built on top of `pico-sdk`.

## Features

- **Architectures**:
  - `rp2040`: ARM Cortex-M0+ (`GCC/ARM_CM0` FreeRTOS port).
  - `rp2350`: ARM Cortex-M33 (`RP2350_ARM_NTZ/non_secure` FreeRTOS port).
- **USB Controller**: Native USB 1.1 Full Speed via TinyUSB (`tinyusb_device`).
- **PIO Subsystems** (`pio/`):
  - `WS2812.pio` / `ws2812.c`: PIO-driven WS2812 RGB output.
  - `split.pio` / `split.c`: Single-wire PIO half-duplex split transport (`HW_HALF_DUPLEX`), alongside hardware UART (`HW_FULL_DUPLEX`) and bit-bang (`SOFT`).
- **Peripherals**: Hardware `ADC` (`hardware_adc`), `I2C` (`i2c_backend.c`), `SPI` (`spi_backend.c`).
- **Persistent Storage & Reservation** (`vial_storage.c`, `platform.cmake`):
  - Reserves the top **24 KiB** of Flash (`DMK_FLASH_RESERVED_SECTORS` sectors × 4096 B: legacy Vial sector, Hall calibration sector, and two 8 KiB `flash_journal` banks). Linker `ASSERT` rejects firmware overlapping the reserved area.
  - Runs on a single CPU core (`configNUMBER_OF_CORES == 1`).

## Building & Flashing

```bash
# Build UF2 and ELF for RP2040
./build_all.sh -b corne --mcu rp2040 -c

# Build and flash via USB (picotool / BOOTSEL)
./build_all.sh -b corne --mcu rp2350 -cu
```

Enter BOOTSEL mode by holding BOOTSEL while resetting, or trigger `K_BOOT` from the keymap.
