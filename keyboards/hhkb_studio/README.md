**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

---

# Introduction

Custom HHKB Studio Firmware — Stock Controller, No Hardware Mods.

Alternative firmware for HHKB Studio keyboards running on the stock STM32L433RCT6 controller, with hot-swappable mechanical switches, a PS/2 pointing stick with three mouse buttons, four capacitive gesture pads, and USB-C and Bluetooth connectivity.

**Documentation:** [Install](docs/en/install.md) • [Models](docs/en/models.md) • [Hardware](docs/en/hw.md) • [Build](docs/en/build.md) • [Config](docs/en/config.md) • [VIA/DIA](docs/en/via.md) • [Debug](docs/en/debug.md) • [Backup & restore](docs/en/backup-restore.md)

> [!WARNING]
> Early development firmware. The ANSI build has been tested on a physical keyboard. We expect the JIS build to work, and hardware verification is still pending. Before flashing, establish a way to restore stock firmware if the DMK application fails to start.

## Supported Keyboards

- HHKB Studio (ANSI: `PD-ID100B`, `PD-ID100Y`)
- HHKB Studio (JIS: `PD-ID120B`, `PD-ID120Y`)

See [Models](docs/en/models.md) for the full list of variants, colorways, and part numbers.

## Features

- ANSI and JIS share the [base definition](via.json). For Key Overrides in [VIA](https://www.usevia.app/) or [DIA](https://aroum.github.io/dmk/dia/), import the extended definition. [Key Overrides setup](docs/en/via.md#key-overrides)
- ANSI and provisional JIS keymaps, a Fn layer, and six-row mechanical scanning with IRQ wake.
- Configurable Hold-Tap, Grave Escape, RGB indicators, Bluetooth profiles and SOCD in VIA/DIA.
- USB HID keyboard, mouse, and media reports (`CAFE:4015` for both layouts).
- PS/2 pointing stick and three physical mouse buttons; the center button is a TrackPoint scroll modifier (hold it and move the stick to scroll, tap it for a middle click).
- Four I²C gesture pads (side strips scroll vertically, front strips scroll horizontally).
- Bluetooth HID through the stock nRF52, with pairing and selection of four profiles via remappable custom keycodes (`0x7E02`–`0x7E10`).
- Battery voltage reporting to the radio and USB peripheral shutdown when VBUS is absent.
- PFU `MAIN` image packaging and `firmup.py` HID tool to validate and transfer images.

Pending features: deep sleep and wake, DIP switches, and full RGB status LED modes.

## Battery power

A [side-by-side comparison](https://github.com/aroum/dmk/pull/48#issuecomment-7753435343) used the same measurement setup for stock B0.09 and DMK.

| Mode | Stock B0.09 | DMK |
|---|---:|---:|
| Boot | 5 mA | ~6 mA |
| BLE connecting (peak) | 7 mA | ~2–9 mA |
| BLE pairing (peak) | 4 mA | ~9–14 mA |
| Idle | 3 mA | ~2–3 mA |
| Typing | 3 mA | ~3 mA |
| Sleep | ~0 mA | ~0 mA |
| Power-off | 0 mA | 0 mA |

The meter was on its 10 A range with about 1 mA resolution. The readings are
approximate (±1 mA), and current below about 1 mA can register as zero.
Idle and typing were comparable at this resolution. The higher pairing peak
likely comes from the status LEDs. DMK flashes all four during pairing, while
stock flashes one blue LED. These readings are peaks during brief events.
See [Power saving](docs/en/power-saving.md) for sleep and wake behavior.

## DIP Switches

Two positions are sampled once at cold boot (active-low; reboot or replug to change modes):

| Switch | Function |
| --- | --- |
| `DIP 1` | [Paranoid Mode](docs/en/install.md#paranoid-mode) |
| `DIP 5 + DIP 6` | [Erase DMK flash pages at `0x0802F000` and enter PFU bootloader](docs/en/config.md#boot-time-recovery) |
| `DIP 6` | [Enter PFU bootloader](docs/en/backup-restore.md#esc--dip-6-at-startup--fault-recovery) |

## External References & Community Teardowns

- [HHKB Studio reverse engineering](https://github.com/Larandar/hhkb-studio-re)
- **FCC ID Official Internal Photos (PDF):** [FCC ID Internal Photographs (fccid.io)](https://fccid.io/m/c43d7d2438f06f734587671a0ccda4a33eedf70136552befb534f8075f53212a.pdf) — high-resolution teardown photographs of internal PCBs, wireless antennas, trackpoint daughterboards, and component layouts.
- **Qiita Teardown & Disassembly Walkthrough (Japanese):** [目覚めるとHHKB Studioのポッチから霊圧が消えていた #分解 (FrozenVoice / Qiita)](https://qiita.com/FrozenVoice/items/1d7dbad19d621e8d434c)
- **Reddit Modding & PCB Discussion:** [Modding HHKB Studio (r/HHKB)](https://www.reddit.com/r/HHKB/comments/1khi71b/modding_hhkb_studio/)
