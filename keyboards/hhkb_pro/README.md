**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

---

# Introduction

Custom HHKB Classic & Hybrid Firmware — Stock Controller, No Hardware Mods.

Alternative firmware for HHKB Professional Classic and Hybrid keyboards. It runs natively on the stock STM32L072: no controller swap, soldering, or disassembly required. You can return to stock firmware in a couple of clicks.

**Documentation:** [Install](docs/en/install.md) • [Models](docs/en/models.md) • [Hardware](docs/en/hw.md) • [Build](docs/en/build.md) • [Config](docs/en/config.md) • [VIA/DIA](docs/en/via.md) • [Debug](docs/en/debug.md) • [Backup & restore](docs/en/backup-restore.md)

> [!TIP]
> The documentation is very comprehensive — it is strongly recommended to read it in full before getting started.

Pre-built firmware for Classic and Classic Type-S is published on [GitHub Releases](https://github.com/aroum/dmk/releases).

## Supported Keyboards

- HHKB Classic (ANSI)
- HHKB Classic Type-S (ANSI and JIS)
- HHKB Hybrid (ANSI and JIS)
- HHKB Hybrid Type-S (ANSI and JIS)

See [Supported models](docs/en/models.md) for the full list of variants, colorways, and part numbers.

## Features

- [VIA](https://www.usevia.app/) / [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html) or Vial for live keymap editing without reflashing.
- Configurable matrix scan rate: 50, 125, 250, 500, or 1000 Hz. Stock firmware scans at about 50 Hz. At 50–500 Hz, optional ×4 hardware ADC oversampling improves precision and reduces noise.
- Optional 5-point travel curve (PCHIP interpolation, configurable points and smoothing) via [VIA](https://www.usevia.app/) / [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html).
- Adjustable actuation point and classic release hysteresis.
- [Rapid Trigger](docs/en/via.md#4-rapid-trigger) with separate press and release sensitivities and a bottom dead zone.
- [SOCD (WASD)](docs/en/via.md#8-socd): opposing cardinal direction resolution (A/D and W/S) with selectable priority and switch delay.
- Two configurable [LEDs on PA8 and PA9](docs/en/via.md#5-led) (`Off`, `Debug heartbeat`, `Caps Lock`, `Fn layer`, `Default layer 2`). Hybrid also supports BT status and battery level indication.
- Mod-Tap and Layer-Tap with [Hold-Tap settings](docs/en/via.md#hold-tap), supporting `MO`, `LT`, `DF`, `TO`, and `TG` (including two base/Fn layer pairs selected via `DF(0)` and `DF(2)` in VIA/DIA; `TT` is not supported).
- Full-featured Bluetooth on Hybrid: up to 4 host profiles, BT/USB switching, all 32 media/consumer usages in the factory Nordic report map, battery level indication, and configurable sleep mode (1–10 Hz matrix wake and OFF timer).

Bluetooth on Hybrid also supports all 32 consumer usages in the factory Nordic report map, including volume, playback, brightness, and browser controls. See [Bluetooth HID limits and media keys](docs/en/via.md#bluetooth-hid-limits).

## Scan Rate and Power Consumption

Selecting 1000 Hz sets the target matrix rate; actual throughput depends on scan duration and load. Hardware tests show a stable 1000 Hz on ANSI and 997 Hz on JIS.

### Classic and Hybrid — USB Power

The 32 MHz CPU clock and supported scan rates are within the MCU's normal operating specifications, not overclocking. The chip remains cool.

| Firmware | Matrix rate | CPU    | ADC oversampling | Current |
| -------- | ----------- | ------ | ---------------- | ------- |
| Stock    | 50 Hz       | 16 MHz | Off              | 7.5 mA  |
| DMK      | 50 Hz       | 32 MHz | On               | 7.5 mA  |
| DMK      | 500 Hz      | 32 MHz | On               | 10 mA   |
| DMK      | 1000 Hz     | 32 MHz | Off              | 12 mA   |

At 1000 Hz, the increase over stock is 4.5 mA. At 50 Hz, DMK matches the measured stock consumption.

On USB power, Hybrid power consumption is similar to Classic, though absolute values may be slightly higher due to the separate Bluetooth chip; the ratio between stock firmware and DMK across all scan rates matches Classic.

### Hybrid — Battery Power

On USB power, the matrix scan rate remains configurable in [VIA](https://www.usevia.app/) / [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html) up to **1000 Hz**. On battery power, it uses the stock-style matrix period of **11 ms — approximately 90.9 Hz**. This is key scanning, not the Bluetooth report rate, which is controlled by the stock Nordic firmware and BLE connection parameters.

Bluetooth, 3.0 V, single-unit measurements. DMK targets stock-like battery consumption. Stock firmware turns OFF directly and has no matrix-wake sleep mode like DMK.

| Mode                              | Stock   | DMK     |
| --------------------------------- | ------- | ------- |
| OFF                               | 0.21 mA | 0.21 mA |
| Sleep with matrix wake, 1 Hz      | —       | 1.44 mA |
| Sleep with matrix wake, 10 Hz     | —       | 1.68 mA |
| Idle                              | 3.28 mA | 3.0 mA  |
| Typing                            | 3.55 mA | 3.8 mA  |
| Typing on Fn layer, LED off       | 3.4 mA  | 3.5 mA  |
| Typing on Fn layer, LED on        | —       | 5.8 mA  |

Stock has no Fn-layer LED indication: its 3.4 mA measurement belongs in the LED-off row. The extra DMK Fn-layer current with the LED on was confirmed to come from that indicator. At 10 Hz, the tester measured 1.68 mA and confirmed reconnection on the first key press.

With **Wake with matrix** off, inactivity or a sleep action enters OFF directly. With it on, sleep powers down sensors and LEDs between matrix probes at a configurable **1–10 Hz** (default 1 Hz). A detected key wakes the keyboard; holding a key briefly helps at low probe rates. **Power off after sleep** sets the battery sleep-to-OFF timeout (default 3 min; 0 never). Both controls are hidden when matrix wake is off. The tester confirmed that the timer reduces current to 0.21 mA after entering OFF. See [Hybrid power settings](docs/en/via.md#6-power).

## DIP Switches

DMK reads all six DIP switches, though only three are currently used.

| Switch      | Function                                                      |
| ----------- | ------------------------------------------------------------- |
| `DIP 1`       | [Paranoid Mode](docs/en/install.md#paranoid-mode)             |
| `DIP 5 + DIP 6` | [Erase DMK settings in EEPROM and enter Bank 1 (at boot)](docs/en/backup-restore.md#dip-5--dip-6) |
| `DIP 6`       | [Enter factory Bank 1 updater](docs/en/backup-restore.md#dip-6) |

## Other HHKB Models

### HHKB Professional 2

The Pro2 uses an 8-bit `M38K07M4L` mask-ROM microcontroller programmed once at the factory, so DMK cannot be ported to the Pro2. The situation is similar for other HHKB models released before 2019.

### HHKB Studio

See [HHKB Studio hardware study](../hhkb_studio/README.md).

### Realforce R3 and Newer

Realforce R3 and newer models use a similar update container format, so stock-controller firmware is also feasible for them. I do not have a compatible keyboard for hardware testing and MCU pinout reverse engineering, so support is not implemented yet.

## Credits

- [SuperEnduro](https://www.reddit.com/user/SuperEnduro/) — for testing and help reverse-engineering Hybrid.
- [guyguilty](https://www.reddit.com/user/guyguilty/) — for testing Classic.
