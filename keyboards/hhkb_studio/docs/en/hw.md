**Language:** [English](hw.md) | [Русский](../ru/hw.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Hardware Architecture and Pinout

The initial DMK target is the US ANSI `PD-ID100B`. Pin tables come from stock B0.09 (`B009`), and live observations were reported on a `PD-ID100` revision A2. The JP `PD-ID120` `B209` image uses the same logical GPIO tables, with a distinct default keymap starting at `0x0801DC74` (basis for the provisional `STUDIO_JIS` build; physical switch assignments and update procedure still need JIS board validation).

## Hardware Platform

| Feature              | HHKB Studio                                           |
| -------------------- | ----------------------------------------------------- |
| **Main MCU**         | STM32L433RCT6 (ARM Cortex-M4F, LQFP64, 256 KB Flash, 64 KB SRAM) |
| **Connectivity**     | USB-C and Bluetooth (Nordic nRF52 over USART2)        |
| **Pointing Device**  | PS/2 pointing stick + 3 physical mouse buttons        |
| **Gesture Controls** | 4× Cypress CY8C4014LQI-422 capacitive gesture pads (I²C1) |
| **Power Source**     | Batteries / USB-C                                     |

- Controller PCB (A2) is marked `27-050-0767-105S V1.5 PFU Mocha KB USB Board`.
- Stock startup derives an 80 MHz SYSCLK from HSI16 through the PLL and divides it by two for a 40 MHz HCLK. USB uses HSI48.
- USB full-speed device peripheral is at `0x40006800` with packet memory at `0x40006C00`.
- Stock application USB is `04FE:0016` (vendor HID usage page `0xFF60`, usage `0x0061`, 32-byte reports). The PFU HID updater enumerates as `04FE:0015` on the A2 revision and `04FE:0016` on earlier revisions (page `0xFF00`, usage `0x0001`, 64-byte reports). Distinguish app from bootloader by **usage page** (`0xFF60`/`0x0061` vs `0xFF00`/`0x0001`), not by PID.
- ST system-memory DFU enumerates as `0483:DF11`. On A2, a short `SW1` press under the space bar resets the MCU and a ~5-second hold enters ROM DFU. The A2 unit reported RDP level 1 (OPTR low byte `0xBB`), which blocks ROM DFU and SWD access to protected flash.

## Mechanical Switch Matrix and Pinout

B0.09 defines a logical 8 × 15 matrix. The active row is driven open-drain low and columns are sampled with pull-ups (a low column indicates a closed switch):

- **Rows 0–7:** `PB15`, `PB14`, `PB13`, `PB12`, `PB11`, `PB10`, `PA15`, `PE15`.
- **Columns 0–14:** `PC15`, `PC14`, `PC2`, `PC12`, `PC11`, `PC10`, `PC9`, `PC8`, `PC7`, `PC6`, `PC0`, `PC4`, `PC3`, `PC1`, `PC13`.
- Rows 0–5 are the physical subset used for bring-up. Keep row 6 (`PA15`) disabled until its role is verified (A2 probing saw row 6, column 4 closed with switches removed and DIP 5 on). Row 7 (`PE15`) is unavailable on LQFP64; stock uses row 7 as a virtual gesture row.
- The ANSI stock default keymap at `0x0801DB70` has four layers (Base, Fn1, Fn2, Fn3) with 120 little-endian 16-bit positions per layer. `Fn1` is at row 3, column 14.

## Pointing Stick, Gesture Pads, LEDs, and DIP Switches

- **PS/2 pointing stick:** `PB5` clock, `PB4` data, `PA1` active-low power control (from disassembly; needs hardware confirmation).
- **Gesture pads:** four Cypress `CY8C4014LQI-422` controllers share `I2C1` on `PB9` (SDA) and `PB8` (SCL). Side-left, front-left, front-right, and side-right use active-low interrupt lines `PB2`, `PB3`, `PB1`, `PB0` and 7-bit addresses `0x08`, `0x09`, `0x0A`, `0x0B` respectively. Sleeping pads can stretch SCL, so the bus is serviced independently of matrix scanning.
- **RGB LEDs:** four RGB LEDs use `PA4–PA7` as selects, `PA8–PA10` as color lines, and `PA14` as the rail gate. Driving `PA14` makes `SWCLK` (`PA14`) unavailable, matching stock firmware.
- **DIP switches:** `SW2` has six positions, matrix-wired on stock row 6 (`PA15`) rather than dedicated GPIO. Positions map to columns 0–5 in order — column pins `PC15`, `PC14`, `PC2`, `PC12`, `PC11`, `PC10`. Two positions have fixed roles, both sampled once at cold boot: [**DIP 6**](backup-restore.md#esc--dip-6-at-startup--fault-recovery) (column 5, `PC10`) requests the PFU bootloader at startup (Classic DIP 6 recovery convention), and **DIP 1** (column 0, `PC15`) enables [**Paranoid Mode**](install.md#paranoid-mode) (keyboard-only USB descriptor — VIA/VIAL/raw-HID/boot interfaces are disabled, matching Classic DIP 1). Both are active-low (ON = 0); reboot/replug to change modes.

## Power, Battery, and VBUS

- **Battery:** `PA0` (`ADC1` input 5) samples battery voltage with the divider enabled by active-low `PD2`.
- **USB VBUS:** `PC5` reads USB VBUS and acts as a stock wake input.

## Inter-Chip UART Link (STM32 ↔ Nordic nRF52)

- The Nordic nRF52 radio runs a separate image above its SoftDevice.
- Stock uses `USART2` on `PA2` (TX) and `PA3` (RX) at 115200 baud, 8N1.
- Exact radio variant and the role of `PB6` still need confirmation.

## Sources

- [B0.09 offline audit attached to DMK issue #38](https://github.com/aroum/dmk/issues/38#issuecomment-7457193318)
- [HHKB Studio A2 hardware reference](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/hardware.md)
- [A2 update and restoration tests](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/flash-path.md)
- [A2 gesture-pad bus and timing](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/touchpad-protocol.md)
- [A2 Bluetooth host transport](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/bt-protocol.md)
- [Stock GPIO and power handling](https://github.com/Larandar/hhkb-studio-re/blob/main/docs/stock-firmware.md)
