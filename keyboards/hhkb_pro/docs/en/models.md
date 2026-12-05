**Language:** [English](models.md) | [Русский](../ru/models.md)

**Documentation:** [Install](install.md) • [Backup & restore](backup-restore.md) • [Build](build.md) • [Config](config.md) • [Models](models.md) • [VIA & Debug](via-debug.md)

# HHKB models and support status

## Comparison

| Feature                  | HHKB Professional Classic                    | HHKB Professional HYBRID                                                                                                                                                                   |
| :----------------------- | :------------------------------------------- | :----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Switch Technology**    | Electro-capacitive EC 45g                    | Electro-capacitive EC 45g                                                                                                                                                                  |
| **Main MCU**             | STM32L072RBT6 (ARM Cortex-M0+, 128 KB flash) | STM32L072RBT6 (ARM Cortex-M0+, 128 KB flash)                                                                                                                                               |
| **Wireless Transceiver** | None (Wired USB-C only)                      | [Taiyo Yuden EYSHCNZWZ](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf) or Kaga FEI EC2832 (nRF52832; likely revision-dependent, PCBs look identical and pinout is likely identical) |
| **Pointing Device**      | None                                         | None                                                                                                                                                                                       |
| **Gesture Controls**     | None                                         | None                                                                                                                                                                                       |
| **Power Source**         | USB-C Bus Power (5V)                         | 2× AA Batteries / USB-C                                                                                                                                                                    |
| **DMK Firmware Status**  | Native Support (1000 Hz, RT)                 | Hardware verified (ANSI 1000 Hz, RT, BLE)                                                                                                                                                  |

## HHKB Classic

DMK firmware runs natively on the factory STM32L072RBT6 microcontroller of the wired USB-C HHKB Professional Classic series. No hardware modifications, soldering, or disassembly are required.

### Supported ANSI Models (60-key US Layout)

The following 7 models represent the physical 60-key ANSI (US Layout) revisions fully supported out of the box:

| Commercial Name                                 | Model Number  | Layout      | Color            | Keycaps         | Switch Type       | Container ID | Firmware Target |
| :---------------------------------------------- | :------------ | :---------- | :--------------- | :-------------- | :---------------- | :----------- | :-------------- |
| **HHKB Professional Classic (White)**           | `PD-KB401W`   | ANSI 60-key | White / Gray     | Printed         | Classic EC 45g    | `AHHX01`     | `classic`       |
| **HHKB Professional Classic (Charcoal)**        | `PD-KB401B`   | ANSI 60-key | Charcoal         | Printed         | Classic EC 45g    | `AHHX01`     | `classic`       |
| **HHKB Professional Classic (White, Blank)**    | `PD-KB401WN`  | ANSI 60-key | White / Gray     | Blank (無刻印)  | Classic EC 45g    | `AHHX01`     | `classic`       |
| **HHKB Professional Classic (Charcoal, Blank)** | `PD-KB401BN`  | ANSI 60-key | Charcoal         | Blank (無刻印)  | Classic EC 45g    | `AHHX01`     | `classic`       |
| **HHKB Classic Type-S (White)**                 | `PD-KB401WSC` | ANSI 60-key | White / Gray     | Printed         | Silent Type-S 45g | `AHHS01`     | `type-s`        |
| **HHKB Classic Type-S (Charcoal)**              | `PD-KB401BSC` | ANSI 60-key | Charcoal         | Printed         | Silent Type-S 45g | `AHHS01`     | `type-s`        |
| **HHKB Classic Type-S (Snow)**                  | `PD-KB401YSC` | ANSI 60-key | Snow (All-White) | Printed / Blank | Silent Type-S 45g | `AHHS01`     | `type-s`        |

---

### Hardware Architecture & Compatibility Notes

1. **Architecture Uniformity:**
   All 7 models share the exact same hardware motherboard architecture:
   - Microcontroller: **STMicroelectronics STM32L072RBT6** (ARM Cortex-M0+, LQFP64, 128 KB Flash, 20 KB SRAM, 6 KB EEPROM).
   - Sensor Board: Capacitive EC matrix (15 columns × 4 rows = 60 keys).
   - Factory Updater: Dual-bank flash layout (Bank 1 recovery bootloader + Bank 2 application firmware).

2. **Keycaps & Color Variants:**
   The suffix `N` in part numbers (e.g. `PD-KB401BN`, `PD-KB401WN`) denotes blank keycaps ("無刻印"). Keycap legends and case colors are purely aesthetic; the underlying electronics and firmware container format (`AHHX01`) are identical.

3. **Classic vs. Type-S:**
   - **Classic (`AHHX01`):** Standard EC switches with full 4.0 mm travel. Uses the `classic` firmware build.
   - **Type-S (`AHHS01`):** Factory silenced EC switches with internal dampening rings and ~3.8 mm travel. Uses the `type-s` firmware build (`HHKB_CLASSIC_TYPE_S` compile flag).

---

### Japanese JIS Models (PD-KB421 Series) — Pending Matrix Verification

| Commercial Name                            | Model Number  | Color         | Layout     | Status                                            |
| :----------------------------------------- | :------------ | :------------ | :--------- | :------------------------------------------------ |
| **HHKB Pro Classic Type-S JIS (Charcoal)** | `PD-KB421BSC` | Charcoal (墨) | 69-key JIS | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB Pro Classic Type-S JIS (White)**    | `PD-KB421WSC` | White (白)    | 69-key JIS | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB Pro Classic Type-S JIS (Snow)**     | `PD-KB421YSC` | Snow (雪)     | 69-key JIS | Builds with `HHKB_JIS`; hardware testing required |

### Technical Analysis & Distinct Official Firmwares

- **Separate Official PFU Firmware Packages for JIS and ANSI:** On the official Japanese PFU portal ([HHKB Firmware Download](https://happyhackingkb.com/jp/download/#fw)), **separate firmware update packages** are distributed for Japanese models:
  - For **Classic Type-S JIS**: `HHKB421_FW_JP_A904.hfb` (whereas ANSI Type-S uses `HHKB401_FW_A803.hfb`, and standard Classic uses `HHKB410_FW_A429.hfb`). The JIS container specifies its own model identifier `AHKS01` (distinct from `AHHS01` for ANSI Type-S).
  - For **Hybrid / Hybrid Type-S JIS**: `HHKB820_FW_JP_A249.hfb` (whereas ANSI Hybrid uses `HHKB800_FW_A048.hfb`).
    Contrary to previous assumptions, the official ANSI and JIS firmware builds are distinct and purpose-built by the manufacturer.
- **Core Hardware Architecture:** The `PD-KB421` series shares the exact same core controller architecture as the ANSI models (STMicroelectronics STM32L072, identical analog sensing frontend, dual-bank bootloader, and USB flasher protocol).
- **Matrix Routing Difference:** The Japanese layout features **69 physical keys** (incorporating arrow cluster, dedicated Kana/Henkan keys, and split spacebar row). Because of the higher key count, the analog multiplexer addressing (U1/U2) and row strobe lines differ from the standard 60-key ANSI matrix (15 columns × 4 rows).
- **Current Status:** DMK includes compilation support with `HHKB_JIS`, with dedicated layout maps `via_classic_jis.json` and `via_hybrid_jis.json`. Firmwares build cleanly; physical hardware verification is in progress.

### Call for Hardware Testers & Volunteers

If you own a `PD-KB421` model, you can assist in verification:

1. **EEPROM Calibration Dump:** Read factory baseline/threshold data at `0x08081000–0x080813FF` to extract factory EC calibration values for the JIS layout.
2. **Matrix Pin Tracing:** Run a diagnostic build with HID Console logging enabled to verify switch-to-coordinate mapping.
3. **VIA/DIA Verification:** Assist in testing key assignments and layers via `via_classic_jis.json`.

Interested volunteers can open an issue or reach out via GitHub Discussions.

---

## HHKB Hybrid and Hybrid Type-S

The HHKB HYBRID family shares the same core controller architecture as the Classic, supplemented by a Nordic Semiconductor nRF52832 Bluetooth Low Energy subsystem and dual-source battery power management.

**Status:** Standard ANSI Hybrid firmware is **verified on physical hardware** using the local patching script over official PFU firmware. Clean builds directly from CI cannot be accepted by the stock bootloader due to nRF validation failure in Bank 1.
**Target Platform:** Dual-chip Architecture (STMicroelectronics STM32 + Taiyo Yuden EYSHCNZWZ / Nordic nRF52832)

The [local build and patch procedure](build.md#hybrid-only-local-build-and-factory-image-patch) replaces the STM32 application in an original PFU update. That preserves proprietary nRF code, so only the build instructions and source are distributable. Flashing via Python patching script has been tested and works on real hardware.

### Bluetooth Polling Rate Considerations

Over USB, the keyboard supports polling rates up to 1000 Hz. Over Bluetooth, however, report frequency is bounded by BLE protocol specifications and Connection Interval negotiations:

- In practice, BLE report rates hover around **~50 Hz** (20 ms interval).
- Changing polling rate in the VIA/DIA configurator while running wirelessly over Bluetooth provides no real benefit and should be locked in firmware to prevent invalid timing assumptions during wireless transmission.
- For instructions on capturing report intervals and PacketLogger traces, see [Debug and HID Console](via-debug.md#bluetooth-hid-report-intervals-on-macos-hybrid).

### Battery Sensing and Level Indication Mechanism (Hybrid)

HHKB Hybrid keyboards operate from two AA batteries (1.5V Alkaline or 1.2V Ni-MH) or via the USB-C bus:

- **Power Source Detection:** The power rail state is monitored via pin `PC13` of the STM32 (`LOW` indicates active USB power, `HIGH` indicates battery operation).
- **Hardware Low-Battery Thresholds:** Rather than continuous voltage measurement via an analog ADC channel, the Hybrid hardware utilizes dedicated hardware voltage comparator stages with output lines tied to discrete digital GPIO inputs on Port B:
  - `PB9`: Critical battery cutoff threshold (**0%**). When this line reads logic `0`, the battery is exhausted.
  - `PB8`: Deep discharge threshold (**5%**). When `PB9` is `1` and `PB8` reads logic `0`, approximately 5% capacity remains.
  - `PB7`: Low-battery warning threshold (**15%**). When `PB8` and `PB9` are `1` and `PB7` reads logic `0`, approximately 15% capacity remains.
  - When all three lines (`PB7`, `PB8`, `PB9`) remain logic `1` (none of the low-battery comparators have tripped), capacity is considered nominal (**100%** / above 15%).

When connected over USB, battery level always reads 100%.

#### Battery LED Indication (Orange LED)

Battery status is shown via the orange LED (pin `PA9` / indicator index 1) in two distinct modes:

1. **On-Demand Battery Level Display (Show Battery):**
   - Triggered via the **BT Battery** keycode (`0x7E0A`), short press of the PC5 power button (if configured in VIA/DIA), or the **Show battery now** control in VIA/DIA Bluetooth settings.
   - The orange LED pulses in 400 ms cycles (200 ms ON, 200 ms OFF):
     - **1 flash:** 0% (critical, shutdown imminent);
     - **2 flashes:** 5% (batteries should be replaced promptly);
     - **3 flashes:** 15% (low battery warning);
     - **4 flashes:** 100% (healthy state, charge > 15%).
2. **Background Low-Battery Warning Flashes:**
   - When enabled in VIA/DIA and battery capacity drops to 15% or below:
     - At **15% level**: One short flash (150 ms) every 30 seconds.
     - At **5% or 0% level**: Two short flashes every 15 seconds.

Battery readings are digitally debounced (requiring 3 consecutive matching samples 1 second apart) and transmitted over SPI to the Nordic nRF52832 to update the standard Bluetooth LE Battery Service (BAS).

---

### Overview

The **HHKB Professional HYBRID** and **HYBRID Type-S** represent the dual-mode (USB-C & Bluetooth Low Energy) generation of the HHKB family.

The primary goal of this subproject is to port the open-source **DMK** firmware to run natively on the keyboard's internal STM32 microcontroller. This brings Vial / VIA/DIA runtime configuration, high-speed EC scanning, customizable actuation points, and Rapid Trigger capabilities to the HYBRID series, while preserving the factory Bluetooth transceiver functionality.

According to hardware teardowns and community contributions, the controller motherboard architecture is closely related to the HHKB Professional Classic, with the addition of a dedicated Bluetooth subsystem, battery power management, and wireless antennas. Crucially, the physical controller PCB is shared across both ANSI and JIS models.

---

### Hardware architecture

#### Dual-chip processing

Unlike simple single-MCU keyboards, the HHKB HYBRID employs an asymmetric dual-controller design:

- **Application & Matrix Processor (STM32):**
  - Microcontroller: STMicroelectronics STM32 series (similar to the STM32L072 ARM Cortex-M0+ found in the Classic).
  - Responsibilities: Driving the capacitive EC matrix multiplexers, high-speed analog ADC sensing, key travel calculations, debounce/filtering, USB-C device stack, and power-saving sleep logic.
- **Wireless & Bluetooth Subsystem (Nordic nRF52832):**
  - Module: **Taiyo Yuden EYSHCNZWZ** ([Datasheet](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf)).
  - Core: **Nordic Semiconductor nRF52832** (32-bit ARM Cortex-M4F @ 64 MHz, 512 KB Flash, 64 KB RAM, Bluetooth 5.0 Low Energy).
  - Responsibilities: Bluetooth LE protocol stack, HID-over-GATT profile, multi-device host pairing storage (up to 4 devices), and RF power control.
- **Inter-Chip Interconnect:**
  - Dedicated high-speed serial bus (UART or SPI with hardware flow control and handshake interrupt lines) connecting the STM32 and nRF52832.
  - The STM32 sends formatted key state reports and battery status to the Nordic module; the Nordic module relays host pairing commands, connection states, and wake-up events to the STM32.

#### Analog EC sensing

- Shares the same discrete capacitive sensing circuit topology as the Classic:
  - Discrete operational amplifier / comparator for integration and charge amplification.
  - Analog multiplexers (e.g. 74HC4051) for column selection.
  - Active-low row drive strobe lines on GPIO.
  - Hardware discharge cycle on capacitor C57 between switch samples.
- ANSI models utilize a 15-column × 4-row matrix (60 keys).
- JIS models utilize an expanded matrix accommodating 69 physical switches.

#### Power and USB

- Dual power sources: 2× AA alkaline / Ni-MH batteries (battery compartment hump) and 5V USB-C.
- Onboard boost/buck DC-DC regulators providing clean 3.3V rails for digital logic and the analog sensing circuit.
- Low-quiescent-current sleep circuitry with auto-off timers and keypress wake-up interrupts.

---

### Development and verification

#### STM32 and stock nRF

The engineering target is to **retain the factory Nordic nRF52832 firmware** and exclusively replace the STM32 application firmware:

1. **Zero RF Certification Risk:** Keeping the factory Bluetooth stack avoids any need for re-certifying RF behavior, Bluetooth qualification, or reimplementing complex Bluetooth LE pairing state machines.
2. **Native DMK Core on STM32:** The STM32 will execute the full DMK firmware (Vial/VIA protocol, dynamic layers, macros, Rapid Trigger, and 1000 Hz USB wired scanning).
3. **Bridge Protocol:** DMK will speak the factory inter-chip protocol over the internal UART/SPI lines to feed keystroke reports to the Nordic module during wireless operation.

#### Remaining hardware checks

1. **Full Non-Destructive Flash Backup:**
   - Dump Flash, EEPROM, and Option Bytes from both the STM32 and the nRF52832 via SWD before modifying any memory contents (verifying Readout Protection / RDP level).
2. **Protocol Analysis:**
   - Tap the internal communication traces between STM32 and EYSHCNZWZ using a logic analyzer or RP2040.
   - Decode the packet framing during:
     - USB connected vs. disconnected transitions.
     - Bluetooth pairing and switching across the 4 paired devices (`Fn + Ctrl + 1..4`).
     - Keystroke press and release transmissions.
     - Battery telemetry reports.
     - Deep sleep entry and wake-up signaling.
3. **Firmware Update Protocol Reversal:**
   - Analyze the PFU Keymap Tool update routines to determine if the official updater flashes both chips or only the STM32.

### Hardware volunteers

We are actively looking for community members owning an HHKB Professional HYBRID or HYBRID Type-S who are willing to participate in reverse-engineering.

#### Equipment

- **SWD Programmer / Debugger:** Segger J-Link, ST-Link v2/v3, or an inexpensive Raspberry Pi Pico / RP2040 running [picoprobe](https://github.com/raspberrypi/picoprobe).
- **Logic Analyzer:** Saleae, Sigrok-compatible 8-channel analyzer (24 MHz), or an RP2040 running an analyzer firmware (e.g., [pico-logic](https://github.com/gusmanb/logicanalyzer)).
- **Basic Lab Tools:** Multimeter, fine probes, and soldering iron for attaching temporary test points.

#### Needed measurements

1. **High-Resolution PCB Scans:** Both top and bottom sides of the motherboard with readable IC part markings.
2. **SWD Pinout Identification:** Locating test pads for the STM32 SWD (`SWDIO`, `SWCLK`, `NRST`, `GND`) and the Nordic module SWD pins.
3. **Firmware Memory Readback:** Verifying if Readout Protection (RDP Level 1 or 0) allows dumping factory Flash and EEPROM images.
4. **Logic Captures:** Protocol dumps of inter-chip traffic during normal operation.

If you have the hardware and want to collaborate, please open a GitHub Issue or reach out via GitHub Discussions.

### Hybrid ANSI and JIS

#### Standard HHKB Professional Hybrid (Wired USB-C + Bluetooth 5.0)

| Commercial Name                       | Model Number | Layout      | Case Color | Keycap Color | Legends        | Switch Type     | Hardware Status                                   |
| :------------------------------------ | :----------- | :---------- | :--------- | :----------- | :------------- | :-------------- | :------------------------------------------------ |
| **HHKB Pro HYBRID (White)**           | `PD-KB800W`  | ANSI 60-key | White      | White / Gray | Dyesub Printed | Standard EC 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID (Charcoal)**        | `PD-KB800B`  | ANSI 60-key | Charcoal   | Charcoal     | Dyesub Printed | Standard EC 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID (White, Blank)**    | `PD-KB800WN` | ANSI 60-key | White      | White / Gray | Blank (無刻印) | Standard EC 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID (Charcoal, Blank)** | `PD-KB800BN` | ANSI 60-key | Charcoal   | Charcoal     | Blank (無刻印) | Standard EC 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID JIS (White)**       | `PD-KB820W`  | JIS 69-key  | White      | White / Gray | Dyesub Printed | Standard EC 45g | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB Pro HYBRID JIS (Charcoal)**    | `PD-KB820B`  | JIS 69-key  | Charcoal   | Charcoal     | Dyesub Printed | Standard EC 45g | Builds with `HHKB_JIS`; hardware testing required |

#### HHKB Professional Hybrid Type-S (Silenced EC + Bluetooth 5.0)

| Commercial Name                              | Model Number  | Layout      | Case Color | Keycap Color | Legends        | Switch Type       | Hardware Status                                   |
| :------------------------------------------- | :------------ | :---------- | :--------- | :----------- | :------------- | :---------------- | :------------------------------------------------ |
| **HHKB Pro HYBRID Type-S (White)**           | `PD-KB800WS`  | ANSI 60-key | White      | White / Gray | Dyesub Printed | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID Type-S (Charcoal)**        | `PD-KB800BS`  | ANSI 60-key | Charcoal   | Charcoal     | Dyesub Printed | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID Type-S (White, Blank)**    | `PD-KB800WNS` | ANSI 60-key | White      | White / Gray | Blank (無刻印) | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID Type-S (Charcoal, Blank)** | `PD-KB800BNS` | ANSI 60-key | Charcoal   | Charcoal     | Blank (無刻印) | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID Type-S (Snow)**            | `PD-KB800YS`  | ANSI 60-key | Snow White | Snow White   | Dyesub Printed | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID Type-S (Snow, Blank)**     | `PD-KB800YNS` | ANSI 60-key | Snow White | Snow White   | Blank (無刻印) | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB Pro HYBRID Type-S JIS (White)**       | `PD-KB820WS`  | JIS 69-key  | White      | White / Gray | Dyesub Printed | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB Pro HYBRID Type-S JIS (Charcoal)**    | `PD-KB820BS`  | JIS 69-key  | Charcoal   | Charcoal     | Dyesub Printed | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB Pro HYBRID Type-S JIS (Snow)**        | `PD-KB820YS`  | JIS 69-key  | Snow White | Snow White   | Dyesub Printed | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB Pro HYBRID Type-S JIS (Snow, Blank)** | `PD-KB820YNS` | JIS 69-key  | Snow White | Snow White   | Blank (無刻印) | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |

#### HHKB Professional Hybrid Type-S 30th Anniversary

| Commercial Name                                  | Model Number   | Layout      | Case Color | Keycap Color | Legends        | Switch Type       | Hardware Status                                   |
| :----------------------------------------------- | :------------- | :---------- | :--------- | :----------- | :------------- | :---------------- | :------------------------------------------------ |
| **HHKB HYBRID Type-S 30th Anniv (Charcoal)**     | `PD-KB800BSC1` | ANSI 60-key | Charcoal   | Charcoal     | Dyesub Printed | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB HYBRID Type-S 30th Anniv (White)**        | `PD-KB800WSC1` | ANSI 60-key | White      | White / Gray | Dyesub Printed | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB HYBRID Type-S 30th Anniv (Snow)**         | `PD-KB800YSC1` | ANSI 60-key | Snow White | Snow White   | Dyesub Printed | Silent Type-S 45g | Hardware verified (via HFB patch)                 |
| **HHKB HYBRID Type-S JIS 30th Anniv (Charcoal)** | `PD-KB820BSC1` | JIS 69-key  | Charcoal   | Charcoal     | Dyesub Printed | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB HYBRID Type-S JIS 30th Anniv (White)**    | `PD-KB820WSC1` | JIS 69-key  | White      | White / Gray | Dyesub Printed | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |
| **HHKB HYBRID Type-S JIS 30th Anniv (Snow)**     | `PD-KB820YSC1` | JIS 69-key  | Snow White | Snow White   | Dyesub Printed | Silent Type-S 45g | Builds with `HHKB_JIS`; hardware testing required |
