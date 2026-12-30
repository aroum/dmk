**Language:** [English](models.md) | [Русский](../ru/models.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# HHKB models

## Comparison

| Feature                  | HHKB Pro Classic                             | HHKB Pro HYBRID                                                                                                                                                                            |
| :----------------------- | :------------------------------------------- | :----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **Switch Technology**    | Topre 45g                                    | Topre 45g                                                                                                                                                                                  |
| **Main MCU**             | STM32L072RBT6 (ARM Cortex-M0+, 128 KB flash) | STM32L072RBT6 (ARM Cortex-M0+, 128 KB flash)                                                                                                                                               |
| **Wireless Transceiver** | None (Wired USB-C only)                      | [Taiyo Yuden EYSHCNZWZ](https://docs.rs-online.com/2d1f/0900766b81699ea1.pdf) or Kaga FEI EC2832 (nRF52832; likely revision-dependent, PCBs look identical and pinout is likely identical) |
| **Pointing Device**      | None                                         | None                                                                                                                                                                                       |
| **Gesture Controls**     | None                                         | None                                                                                                                                                                                       |
| **Power Source**         | USB-C Bus Power (5V)                         | 2× AA Batteries / USB-C                                                                                                                                                                    |

## HHKB Pro Classic

DMK firmware runs natively on the factory STM32L072RBT6 microcontroller of the wired USB-C HHKB Pro Classic series. No hardware modifications, soldering, or disassembly are required.

### HHKB Pro Classic

Build flag: `HHKB_CLASSIC`. Switches: Topre 45g, ANSI (60 keys), container `AHHX01`.

| Commercial Name                        | Model Number | Color        | Keycaps |
| :------------------------------------- | :----------- | :----------- | :------ |
| **HHKB Pro Classic (White)**           | `PD-KB401W`  | White / Gray | Printed |
| **HHKB Pro Classic (Charcoal)**        | `PD-KB401B`  | Charcoal     | Printed |
| **HHKB Pro Classic (White, Blank)**    | `PD-KB401WN` | White / Gray | Blank   |
| **HHKB Pro Classic (Charcoal, Blank)** | `PD-KB401BN` | Charcoal     | Blank   |

### HHKB Pro Classic Type-S

Build flag: `HHKB_CLASSIC_TYPE_S`. Switches: silenced Topre 45g, ANSI (60 keys), container `AHHS01`.

| Commercial Name                        | Model Number  | Color        | Keycaps         |
| :------------------------------------- | :------------ | :----------- | :-------------- |
| **HHKB Pro Classic Type-S (White)**    | `PD-KB401WSC` | White / Gray | Printed         |
| **HHKB Pro Classic Type-S (Charcoal)** | `PD-KB401BSC` | Charcoal     | Printed         |
| **HHKB Pro Classic Type-S (Snow)**     | `PD-KB401YSC` | Snow         | Printed / Blank |

### HHKB Pro Classic Type-S JIS

Build flags: `HHKB_CLASSIC_TYPE_S`, `HHKB_JIS`, `HHKB_SCAN_JIS_PACKED=1`. Switches: silenced Topre 45g, JIS (69 keys), container `AHKS01`.

| Commercial Name                            | Model Number  | Color        |
| :----------------------------------------- | :------------ | :----------- |
| **HHKB Pro Classic Type-S JIS (White)**    | `PD-KB421WSC` | White / Gray |
| **HHKB Pro Classic Type-S JIS (Charcoal)** | `PD-KB421BSC` | Charcoal     |
| **HHKB Pro Classic Type-S JIS (Snow)**     | `PD-KB421YSC` | Snow         |

### Technical Analysis & Distinct Official Firmwares

- **Separate Official PFU Firmware Packages for JIS and ANSI:** On the official Japanese PFU portal ([HHKB Firmware Download](https://happyhackingkb.com/jp/download/#fw)), **separate firmware update packages** are distributed for Japanese models: **Classic Type-S JIS** uses `HHKB421_FW_JP_A904.hfb` (`AHKS01`), whereas ANSI Type-S uses `HHKB401_FW_A803.hfb` (`AHHS01`), and standard Classic uses `HHKB410_FW_A429.hfb` (`AHHX01`).
- **Core Hardware Architecture:** The `PD-KB421` series shares the exact same core controller architecture as the ANSI models (STMicroelectronics STM32L072, identical analog sensing frontend, dual-bank bootloader, and USB flasher protocol).
- **Matrix Routing Difference:** The Japanese layout features **69 physical keys** (incorporating arrow cluster, dedicated Kana/Henkan keys, and split spacebar row). Because of the higher key count, the analog multiplexer addressing (U1/U2) and row strobe lines differ from the standard 60-key ANSI matrix (15 columns × 4 rows).
- **Layout:** uses the unified [via.json](../../via.json) layout definition.

---

## HHKB Pro HYBRID and HHKB Pro HYBRID Type-S

The HHKB Pro HYBRID family shares the same core controller architecture as the Classic, supplemented by a **Taiyo Yuden EYSHCNZWZ** or **Kaga FEI EC2832** wireless module (Nordic Semiconductor nRF52832, revision-dependent) for Bluetooth Low Energy 5.0 and dual-source battery/USB-C power management.

The [local build and patch procedure](build.md#hybrid-local-build) replaces the STM32 application in an original PFU update (`HHKB800_FW_A048.hfb` or `HHKB820_FW_JP_A249.hfb`). That preserves proprietary nRF52832 code, so only the build instructions and source are distributable. Flashing via the Python patching script is verified on real hardware.

### Bluetooth Polling Rate Considerations

Over USB, the keyboard supports polling rates up to 1000 Hz. On battery power and over Bluetooth:

- Battery matrix scanning runs at approximately **90.9 Hz** (11 ms period).
- Actual BLE HID report frequency is bounded by BLE Connection Interval negotiations and typically hovers around **~50 Hz** (20 ms interval).
- Changing polling rate in the VIA/DIA configurator while running wirelessly over Bluetooth does not change the BLE interval.
- For instructions on capturing report intervals and PacketLogger traces, see [Bluetooth HID report intervals on macOS](debug.md#bluetooth-hid-intervals-hybrid).
- For battery sensing, voltage thresholds, orange LED indication, dual-chip architecture, and pinout, see [Hardware](hw.md).

### HHKB Pro HYBRID

Build flag: `HHKB_HYBRID`. Switches: Topre 45g, ANSI (60 keys), USB-C and Bluetooth 5.0.

| Commercial Name                       | Model Number | Case Color | Keycap Color | Legends |
| :------------------------------------ | :----------- | :--------- | :----------- | :------ |
| **HHKB Pro HYBRID (White)**           | `PD-KB800W`  | White      | White / Gray | Printed |
| **HHKB Pro HYBRID (Charcoal)**        | `PD-KB800B`  | Charcoal   | Charcoal     | Printed |
| **HHKB Pro HYBRID (White, Blank)**    | `PD-KB800WN` | White      | White / Gray | Blank   |
| **HHKB Pro HYBRID (Charcoal, Blank)** | `PD-KB800BN` | Charcoal   | Charcoal     | Blank   |

### HHKB Pro HYBRID JIS

Build flags: `HHKB_HYBRID`, `HHKB_JIS`, `HHKB_SCAN_JIS_PACKED=1`, `HHKB_SCAN_ROW_ORDER=1`, `HHKB_SCAN_USB_FAST=1`. Switches: Topre 45g, JIS (69 keys), USB-C and Bluetooth 5.0.

| Commercial Name                    | Model Number | Case Color | Keycap Color | Legends |
| :--------------------------------- | :----------- | :--------- | :----------- | :------ |
| **HHKB Pro HYBRID JIS (White)**    | `PD-KB820W`  | White      | White / Gray | Printed |
| **HHKB Pro HYBRID JIS (Charcoal)** | `PD-KB820B`  | Charcoal   | Charcoal     | Printed |

### HHKB Pro HYBRID Type-S

Build flag: `HHKB_HYBRID`. Switches: silenced Topre 45g, ANSI (60 keys), USB-C and Bluetooth 5.0.

| Commercial Name                              | Model Number  | Case Color | Keycap Color | Legends |
| :------------------------------------------- | :------------ | :--------- | :----------- | :------ |
| **HHKB Pro HYBRID Type-S (White)**           | `PD-KB800WS`  | White      | White / Gray | Printed |
| **HHKB Pro HYBRID Type-S (Charcoal)**        | `PD-KB800BS`  | Charcoal   | Charcoal     | Printed |
| **HHKB Pro HYBRID Type-S (White, Blank)**    | `PD-KB800WNS` | White      | White / Gray | Blank   |
| **HHKB Pro HYBRID Type-S (Charcoal, Blank)** | `PD-KB800BNS` | Charcoal   | Charcoal     | Blank   |
| **HHKB Pro HYBRID Type-S (Snow)**            | `PD-KB800YS`  | Snow       | Snow         | Printed |
| **HHKB Pro HYBRID Type-S (Snow, Blank)**     | `PD-KB800YNS` | Snow       | Snow         | Blank   |

### HHKB Pro HYBRID Type-S JIS

Build flags: `HHKB_HYBRID`, `HHKB_JIS`, `HHKB_SCAN_JIS_PACKED=1`, `HHKB_SCAN_ROW_ORDER=1`, `HHKB_SCAN_USB_FAST=1`. Switches: silenced Topre 45g, JIS (69 keys), USB-C and Bluetooth 5.0.

| Commercial Name                              | Model Number  | Case Color | Keycap Color | Legends |
| :------------------------------------------- | :------------ | :--------- | :----------- | :------ |
| **HHKB Pro HYBRID Type-S JIS (White)**       | `PD-KB820WS`  | White      | White / Gray | Printed |
| **HHKB Pro HYBRID Type-S JIS (Charcoal)**    | `PD-KB820BS`  | Charcoal   | Charcoal     | Printed |
| **HHKB Pro HYBRID Type-S JIS (Snow)**        | `PD-KB820YS`  | Snow       | Snow         | Printed |
| **HHKB Pro HYBRID Type-S JIS (Snow, Blank)** | `PD-KB820YNS` | Snow       | Snow         | Blank   |

### HHKB Pro HYBRID Type-S 30th Anniversary

Build flag: `HHKB_HYBRID`. Switches: silenced Topre 30g, ANSI (60 keys), USB-C and Bluetooth 5.0.

| Commercial Name                                        | Model Number   | Case Color | Keycap Color | Legends |
| :----------------------------------------------------- | :------------- | :--------- | :----------- | :------ |
| **HHKB Pro HYBRID Type-S 30th Anniversary (White)**    | `PD-KB800WSC1` | White      | White / Gray | Printed |
| **HHKB Pro HYBRID Type-S 30th Anniversary (Charcoal)** | `PD-KB800BSC1` | Charcoal   | Charcoal     | Printed |
| **HHKB Pro HYBRID Type-S 30th Anniversary (Snow)**     | `PD-KB800YSC1` | Snow       | Snow         | Printed |

### HHKB Pro HYBRID Type-S JIS 30th Anniversary

Build flags: `HHKB_HYBRID`, `HHKB_JIS`, `HHKB_SCAN_JIS_PACKED=1`, `HHKB_SCAN_ROW_ORDER=1`, `HHKB_SCAN_USB_FAST=1`. Switches: silenced Topre 30g, JIS (69 keys), USB-C and Bluetooth 5.0.

| Commercial Name                                            | Model Number   | Case Color | Keycap Color | Legends |
| :--------------------------------------------------------- | :------------- | :--------- | :----------- | :------ |
| **HHKB Pro HYBRID Type-S JIS 30th Anniversary (White)**    | `PD-KB820WSC1` | White      | White / Gray | Printed |
| **HHKB Pro HYBRID Type-S JIS 30th Anniversary (Charcoal)** | `PD-KB820BSC1` | Charcoal   | Charcoal     | Printed |
| **HHKB Pro HYBRID Type-S JIS 30th Anniversary (Snow)**     | `PD-KB820YSC1` | Snow       | Snow         | Printed |
