# HHKB Studio hardware

The initial DMK target is the US ANSI PD-ID100B. The pin tables come from stock B0.09 (B009), and the live results below were reported on a PD-ID100 revision A2. The JP PD-ID120 B209 image uses the same logical GPIO tables. Its distinct default keymap starts at `0x0801DC74` and provides the basis for the provisional JIS DMK build. Physical switch assignments and the update procedure still need JIS board validation.

## Main controller and USB

- STM32L433RCT6, Cortex-M4F in LQFP64, with 256 KiB flash and 64 KiB SRAM. The A2 controller PCB is marked `27-050-0767-105S V1.5 PFU Mocha KB USB Board`.
- Stock startup derives an 80 MHz SYSCLK from HSI16 through the PLL and divides it by two for a 40 MHz HCLK. USB uses HSI48.
- The USB full-speed device peripheral is at `0x40006800` with packet memory at `0x40006C00`. Use the STM32 FS device driver for this peripheral.
- Stock application USB is `04FE:0016` with vendor HID usage page `0xFF60`, usage `0x0061`, and 32-byte reports. The PFU HID updater enumerates as `04FE:0015`, page `0xFF00`, usage `0x0001`, with 64-byte reports.
- ST system-memory DFU enumerates as `0483:DF11`. On A2, a short SW1 press under the space bar resets the MCU and a hold of about five seconds enters ROM DFU. The A2 unit reported RDP level 1 (OPTR low byte `0xBB`), which blocks ROM DFU and SWD access to protected flash.

## Flash layout

Ranges are start-inclusive and end-exclusive.

- `0x08000000–0x08008400` contains the PFU bootloader code and the 16-byte application record at `0x08008000`. Keep the region outside the DMK image. The PFU updater rewrites the record itself.
- `0x08008400` is the application vector-table address and the destination for the stock `MAIN` payload. The B0.09 payload is 92,750 bytes including its trailer.
- Stock code references settings at `0x0802F000` and `0x0802F108`. Treat `0x0802F000` as the provisional upper bound for the DMK application and leave settings allocation and updater erase bounds to validation. Stock also accesses an external I²C EEPROM at `0x54`.
- The stock update container holds six payloads: `MAIN` for the STM32, `BT` for the Nordic radio, and `TP1`–`TP4` for the gesture controllers. DMK bring-up targets `MAIN` only.

The A2 dossier records a successful PFU HID update to a custom prober and a return to stock B0.09 through the prober's bootloader handoff. The local backups include the PFU loader and a 226,616-byte flash dump. The dump covers less than the 262,144-byte flash address space. Stock restore after an application that fails before handoff remains unverified. RDP regression mass-erases flash, including the PFU loader.

## Mechanical switch matrix

B0.09 defines a logical 8 × 15 matrix. The active row is driven open-drain low and the columns are sampled with pull-ups. A low column indicates a closed switch.

- Rows 0–7, in order: `PB15 PB14 PB13 PB12 PB11 PB10 PA15 PE15`.
- Columns 0–14, in order: `PC15 PC14 PC2 PC12 PC11 PC10 PC9 PC8 PC7 PC6 PC0 PC4 PC3 PC1 PC13`.
- Rows 0–5 are the provisional physical subset for bring-up. Keep row 6 (`PA15`) disabled until its role is verified. A2 probing saw row 6, column 4 closed with the keyswitches removed and DIP 5 on, so check DIP mapping before treating this row as switch input. Row 7's `PE15` is unavailable on LQFP64. Stock uses row 7 as a virtual gesture row.
- The ANSI stock default keymap at `0x0801DB70` has four layers (Base, Fn1, Fn2, Fn3), with 120 little-endian 16-bit positions per layer. It provides a starting point for mapping coordinates to DMK keycodes, including the three mouse buttons. Fn1 is at row 3, column 14.

## Secondary hardware

- Stock PS/2 pointing-stick code uses `PB5` for clock, `PB4` for data and `PA1` for active-low power control. These assignments come from disassembly and need hardware confirmation.
- Four Cypress CY8C4014LQI-422 gesture controllers share I²C1 on `PB9` (SDA) and `PB8` (SCL). Side-left, front-left, front-right and side-right use active-low interrupt lines `PB2 PB3 PB1 PB0` and 7-bit addresses `0x08 0x09 0x0A 0x0B`, respectively. The front-right address comes from the stock table. The other three were read on A2. Sleeping pads can stretch SCL, so service the bus independently of matrix scanning.
- The Nordic nRF52 radio runs a separate image above its SoftDevice. Stock uses USART2 on `PA2` (TX) and `PA3` (RX) at 115200 baud, 8N1. The exact radio variant and the role of its `PB6` control line still need confirmation.
- The stock battery path samples `PA0` (ADC1 input 5) with the divider enabled by active-low `PD2`. `PC5` reads USB VBUS and is a stock wake input. Verify the divider scale, current draw and wake behavior on hardware.
- Four RGB LEDs use `PA4–PA7` as selects, `PA8–PA10` as color lines, and `PA14` as the rail gate. The DIP block (SW2) has six positions. Its complete mapping is open.

## Sources

- [B0.09 offline audit attached to DMK issue #38](https://github.com/aroum/dmk/issues/38#issuecomment-7457193318)
- [HHKB Studio A2 hardware reference](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/hardware.md)
- [A2 update and restoration tests](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/flash-path.md)
- [A2 gesture-pad bus and timing](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/touchpad-protocol.md)
- [A2 Bluetooth host transport](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/bt-protocol.md)
- [Stock GPIO and power handling](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/stock-firmware.md)
