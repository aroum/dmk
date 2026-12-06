**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

# HHKB Studio

[HHKB Studio reverse engineering](https://github.com/Larandar/hhkb-studio-re)

**Status:** Hardware research and USB bring-up planning

The HHKB Studio uses hot-swappable mechanical switches, a pointing stick with
three mouse buttons, four capacitive gesture pads, and USB-C and Bluetooth
connectivity.

- [Hardware reference](docs/en/hw.md)
- [DMK implementation plan](docs/en/implementation-plan.md)

### External References & Community Teardowns

- **FCC ID Official Internal Photos (PDF):**\
  [FCC ID Internal Photographs (fccid.io)](https://fccid.io/m/c43d7d2438f06f734587671a0ccda4a33eedf70136552befb534f8075f53212a.pdf)\
  High-resolution laboratory teardown photographs of internal PCBs, wireless antennas, trackpoint daughterboards, and component layouts submitted for FCC certification.

- **Qiita Teardown & Disassembly Walkthrough (Japanese):**
  [目覚めるとHHKB Studioのポッチから霊圧が消えていた #分解 (FrozenVoice / Qiita)](https://qiita.com/FrozenVoice/items/1d7dbad19d621e8d434c)
  Detailed disassembly steps showing the lower chassis screw layout (under rubber feet and battery compartment), flat ribbon cable connectors, multi-layer stacked PCB architecture, switch removal requirement, and pointing stick module mounting.

- **Reddit Modding & PCB Discussion:**
  [Modding HHKB Studio (r/HHKB)](https://www.reddit.com/r/HHKB/comments/1khi71b/modding_hhkb_studio/)
  Community discussion covering teardown observations, internal construction, switch swapping, and hardware modding notes.

### Models

| Commercial Name                  | Model Number | Layout                | Case Color | Keycap Color | Switch Type                      | Hardware Status        |
| :------------------------------- | :----------- | :-------------------- | :--------- | :----------- | :------------------------------- | :--------------------- |
| **HHKB Studio (Charcoal, ANSI)** | `PD-ID100B`  | ANSI 60-key + 3 Mouse | Charcoal   | Charcoal     | Mechanical Linear 45g (Hot-swap) | Hardware Investigation |
| **HHKB Studio (Snow, ANSI)**     | `PD-ID100Y`  | ANSI 60-key + 3 Mouse | Snow White | Snow White   | Mechanical Linear 45g (Hot-swap) | Hardware Investigation |
| **HHKB Studio (Charcoal, JIS)**  | `PD-ID120B`  | JIS 69-key + 3 Mouse  | Charcoal   | Charcoal     | Mechanical Linear 45g (Hot-swap) | Hardware Investigation |
| **HHKB Studio (Snow, JIS)**      | `PD-ID120Y`  | JIS 69-key + 3 Mouse  | Snow White | Snow White   | Mechanical Linear 45g (Hot-swap) | Hardware Investigation |
