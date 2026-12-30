**Language:** [English](hw.md) | [Русский](../ru/hw.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Hardware Architecture and Pinout

Based on board teardowns and community findings, the Hybrid controller PCB is structurally close to HHKB Professional Classic, supplemented with a dedicated Bluetooth subsystem, battery power management, and wireless antennas. The physical controller PCB is shared between ANSI and JIS models.

## Hardware Platform Comparison

| Feature              | HHKB Pro Classic                             | HHKB Pro HYBRID                                                                                                                                      |
| -------------------- | -------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Main MCU**         | STM32L072RBT6 (ARM Cortex-M0+, 128 KB Flash) | STM32L072RBT6 (ARM Cortex-M0+, 128 KB Flash)                                                                                                         |
| **Connectivity**     | Wired USB-C                                  | USB-C and Bluetooth 5.0 ([Taiyo Yuden EYSHCNZWZ](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf) or Kaga FEI EC2832, nRF52832; revision-dependent, PCBs and pinouts are identical) |
| **Power Source**     | USB-C (5 V)                                  | 2× AA batteries / USB-C (5 V)                                                                                                                        |

## Dual-Chip Architecture (Hybrid)

The HHKB Pro HYBRID architecture is identical to HHKB Pro Classic, supplemented with a Bluetooth wireless module:

- **Matrix & Logic MCU (STM32):**
  - Microcontroller: STMicroelectronics `STM32L072RBT6` (ARM Cortex-M0+, 128 KB Flash, same as Classic).
  - Responsibilities: EC matrix multiplexer control, high-speed ADC sampling, travel calculation, debounce/filtering, USB-C stack, and low-power sleep logic.
- **Bluetooth Wireless Subsystem (Nordic nRF52832):**
  - Module: **Taiyo Yuden EYSHCNZWZ** ([Datasheet](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf)) or Kaga FEI EC2832 (revision-dependent).
  - Core: **Nordic Semiconductor nRF52832** (32-bit ARM Cortex-M4F @ 64 MHz, 512 KB Flash, 64 KB RAM, Bluetooth 5.0 Low Energy).
  - Responsibilities: BLE protocol stack, HID-over-GATT profile, host pairing storage (up to 4 devices), and radio power management.
- **Inter-Chip Link:**
  - Dedicated high-speed bus (SPI with hardware flow control and handshake interrupt lines) between STM32 and nRF52832.
  - STM32 sends key reports and battery status to Nordic; Nordic sends pairing commands, connection states, and wake events to STM32.

## Matrix Scanning and Pinout

- **Matrix:** 4 rows × 15 columns (ANSI, 60 keys) or up to 5 rows × 15 columns (JIS, 69 physical switches via `populated` mask).
- **Rows:** `PB0`, `PB1`, `PB2`, `PB10` (`GPIOB` masks: `0x001`, `0x002`, `0x004`, `0x400`); for JIS also `PB11` (`0x800`), active-low strobe lines.
- **Columns:** two 74HC4051 analog multiplexers (`PC6` — U1 cols 0–7, `PB15` — U2 cols 8–14; `PB12`–`PB14` — channel address).
- **Analog path:** `PC14` sensor power, `PC7` op-amp/comparator enable, `PC8` C57 storage capacitor discharge pulse, `PA1` ADC input (`ADC1_IN1`).
- **Scanner:** timer-driven SRAM scan with TIM2 analog delays; USB scan rate selectable 50–1000 Hz, with [`HHKB_SOF_LOCK=1`](config.md#usb-sof-synchronization) aligning phase to USB frames.

## DIP Switches, LEDs, and Factory Calibration

- **DIP switches:** `PA3`–`PA7` and `PC4`, active-low (`DIP 1` = [Paranoid Mode](install.md#paranoid-mode), `DIP 6` = [Bank 1 recovery](backup-restore.md#dip-6), `DIP 5+DIP 6` = [erase DMK EEPROM + Bank 1](backup-restore.md#dip-5--dip-6); `DIP 2`–`DIP 5` have no fixed layout actions).
- **LEDs:** `PA8` (blue, default Caps Lock) and `PA9` (orange, default Fn layer). Both reassignable in VIA/DIA.
- **Factory calibration:** classic-mode factory thresholds are loaded from EEPROM at boot, preserving per-board thresholds with a single DMK image. User calibration stores per-key base and peak in [compressed EEPROM snapshots](config.md#compressed-eeprom-storage).

## Hybrid Only: Power, Nordic SPI, and Battery

### Power and USB

- Dual power sources: 2× AA alkaline or Ni-MH batteries (in battery compartment) and 5 V USB-C.
- On-board boost/buck DC-DC regulators providing clean 3.3 V rails for digital logic and analog sensing.
- Ultra-low quiescent sleep circuits, auto-off timers, and key-press wake interrupts.
- **Power source detection (`PC13`):** `LOW` = USB, `HIGH` = battery. On battery, CPU/ADC clocks switch to stock-style 4 MHz / 1 MHz (`LowPowerAutoPowerOff`, fixed 11 ms matrix period ~90.9 Hz, USB/HSI48 disabled, 100 ms cable poll).

### Nordic SPI, `PD2`, and `PC5`

- **Bus & control lines:** stock nRF52832 acts as SPI Master on `PA15` (NSS), `PB3` (SCK), `PB4` (MISO), and `PB5` (MOSI) in **SPI Mode 3** (`CPOL=1`, `CPHA=1`, 125 kHz); STM32 acts as SPI Slave (`SPI1`). `PB6` is used by STM32 to request polling (attention), and `PD2` controls radio enable (`HIGH` at Bank 2 boot until SPI slave and IRQ are ready, `LOW` during scanning/sleep/OFF). STM32 application resides in Bank 2 starting at `0x08010000`; the patcher preserves the nRF52832 image.
- **Sleep and OFF:** all Hybrid builds use stock-style OFF (Nordic idle `0x02`/`0x03` exchange, STM32 STOP without holding `PD2`, resume via `PC5` ~1 s without reset; 10 s hold cancels power-on). `PC5` actions (0–0.5 s and 2 s) are configured in [VIA/DIA → Power](via.md#6-power). Critical-battery emergency STOP (`PB9` LOW) masks `PC5` and wakes only on USB reset.
- **Differences from stock sleep and OFF:** stock enters OFF directly; DMK adds optional matrix-wake sleep (1–10 Hz probe rate, default 1 Hz) before entering OFF. On the tested unit, OFF reached 0.21 mA. See [battery power measurements](../../README.md#hybrid--battery-power).

#### SPI Protocol (STM32 ↔ Nordic nRF52832)

Every STM32 response starts with sync byte `0xAA`, followed by payload and trailing `0x00`:

- **Poll commands (nRF52832 → STM32):**
  - `0x01`: handshake / hello (STM32 replies `0xAA 0xE5`).
  - `0x02`: main input and control poll (8-byte payload):
    - if a control command is active, byte 0 carries flag `0x40` (for pairing `0x03` or idle/OFF `0x04`) or `0x10` (for profile select `0x06`);
    - if battery level is pending, byte 0 carries `0x80` (prompting nRF52832 to read `0x05`);
    - otherwise STM32 pops the next 8-byte entry from the 8-item input queue (or current state): packet type `0x01` for 6KRO keyboard report or `0x02` for 4-byte consumer/media bitmask.
  - `0x03`: pairing/idle subcommand (2 bytes): `0x01 <slot>` starts pairing in slot `0–3`; `0x10 0x00` confirms idle/OFF (`0x04`).
  - `0x05`: read smoothed battery level (`0`–`100`, 1 byte).
  - `0x06`: read target Bluetooth profile slot (`0–3`, 1 byte) on switch.
- **Radio notifications (nRF52832 → STM32, 2 bytes):**
  - `0x83` + status byte: `0x02` — pairing active; `0x01` — disconnected / pairing stopped; `(slot << 4) | 0x03` (slots `0–3`) — profile connected and keyboard wake.
  - `0x85`, `0x61`, `0x93`: 2-byte status notifications acknowledged without state change.

### Battery Monitoring and Indication (Hybrid)

The HHKB HYBRID motherboard does not measure battery voltage via an ADC divider. Instead, three discrete voltage comparators are connected to STM32 digital inputs (`0` when threshold triggers):

| Level                  | STM32 Input              | Voltage                         | Indication (orange LED) |
| ---------------------- | ------------------------ | ------------------------------- | ----------------------- |
| **100%** (above 15%)   | `PB7`, `PB8`, `PB9` = `1` | 3.00–2.25 V                    | 4 blinks                |
| **15%**                | `PB7` = `0`              | 2.24–2.14 V                     | 3 blinks                |
| **5%**                 | `PB8` = `0`              | 2.13–2.03 V                     | 2 blinks                |
| **0%** (critical)      | `PB9` = `0`              | ≤ 2.02 V (shutoff by 1.71 V)    | 1 blink                 |

A `100%` reading means no low-battery comparator threshold is active, not a full charge. USB connection does not charge batteries.

#### LED Charge Indication (Orange LED)

Indication is output on the orange LED (`PA9` / indicator 1) in two modes:

1. **Battery level request (Show battery):**
   - Triggered by **BT Battery** keycode (`0x7E08`), short press of power button `PC5` (if configured in VIA/DIA), or **Show battery now** in VIA/DIA.
   - Outputs 150 ms orange blinks:
     - **1 blink:** 0% (critical);
     - **2 blinks:** 5%;
     - **3 blinks:** 15% (low);
     - **4 blinks:** 100% (normal, above 15%).
2. **Background low-battery warning:**
   - When enabled in VIA/DIA and charge drops to 15% or below:
     - At **15%**: one short blink (150 ms) every 30 seconds.
     - At **5% or 0%**: two short blinks every 15 seconds.

Battery telemetry is also smoothed (3 consecutive stable readings at 1-second intervals) and sent over SPI to Nordic nRF52832 for standard BLE HID Battery Service (BAS) reporting.

## Attribution and License

ANSI matrix pinout and SPI protocol draw on [l3tnun/hhkb_hybrid](https://github.com/l3tnun/hhkb_hybrid). Its `nrf_spi.c` and `power.c` carry MIT headers; only protocol handling and STOP wake sequence were adapted. Full attribution and license text are in [LICENSE.protocol](../../modules/hybrid/LICENSE.protocol). Factory and modified PFU containers are not included in Git.

## Inter-Chip SPI Connection (STM32 ↔ Nordic nRF52832)

In the HHKB Hybrid architecture, **Nordic is the SPI Master** and **STM32 is the SPI Slave**:

- **SPI Configuration:**
  - **STM32:** `SPI1` peripheral in Slave mode
  - **Nordic:** `SPI0` peripheral in Master mode
  - **SPI Mode:** Mode 3 (`CPOL = 1`, `CPHA = 1`)
  - **Format:** 8-bit, MSB first
  - **Bus Clock (Nordic SPI clock):** 125 kHz

- **SPI Pin Mapping (cross-referenced with [EYSHCNZWZ datasheet](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf)):**
  - **SCK:** STM32 `PB3` ↔ Nordic `P0.25` (Module **Pin 27**)
  - **MISO:** STM32 `PB4` ↔ Nordic `P0.24` (Module **Pin 26**)
  - **MOSI:** STM32 `PB5` ↔ Nordic `P0.23` (Module **Pin 25**)
  - **CS / NSS:** STM32 `PA15` ↔ Nordic `P0.22` (Module **Pin 24**)

- **Control & Interrupt Lines:**
  - **STM32 `PB6` → Nordic `P0.18`:** Request / Wakeup line (Attention). When STM32 needs to send a key report or battery status, it pulls this line `LOW` briefly, prompting Nordic to initiate an SPI transaction.
  - **STM32 `PD2`:** Nordic Enable / Power control line. Driven `LOW` during normal active operation to enable the radio module.
