**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

---

# Introduction

DMK firmware for **Nizkoteno** — a 10-key RP2040-based chorded and predictive keyboard.

Nizkoteno runs on the RP2040 microcontroller and supports multiple layout profiles: a minimal default keymap, a standalone [PNCATEHO](docs/en/layout-pncateho.md) chorded layout, a predictive [T8](docs/en/layout-t8.md) Russian input mode, and an experimental language-model profile for completion and correction.

**Documentation:** [Build](docs/en/build.md) • [Default layout](docs/en/layout-default.md) • [PNCATEHO layout](docs/en/layout-pncateho.md) • [T8 layout](docs/en/layout-t8.md) • [T8 & model licensing](docs/en/t8-licensing.md)

> [!TIP]
> The documentation covers build flags, keymaps, flash layout, and data licensing — it is recommended to read it before building or distributing firmware.

## Features

- RP2040 target selected automatically by the keyboard configuration.
- [VIA](https://www.usevia.app/) / Vial support for live keymap editing (`via.json`, `vial.json`, and profile-specific generated definitions).
- Multiple selectable build profiles: `NIZKOTENO_DEFAULT`, `NIZKOTENO_PNCATEHO`, `NIZKOTENO_T8`, and `NIZKOTENO_LANGUAGE_MODEL`.
- Predictive Russian T8 input with up to 400,000 word forms, bigrams, and INT8 S1 neural ranking.
- Experimental PNCATEHO completion and correction powered by S1/S2 language models.
- Dedicated flash journal banks for VIA/Vial keymaps and language-model settings.

## Layout Profiles

Each profile is built in its own build directory using a CMake `-DDEFINE=...` flag. See the [build guide](docs/en/build.md#nizkoteno-layouts) for full commands and options.

| Profile | CMake definition | Description |
| --- | --- | --- |
| [Default](docs/en/layout-default.md) | `-DDEFINE=NIZKOTENO_DEFAULT` | Minimal 10-key base + `FN1` layout with a `Ctrl+C` chord |
| [PNCATEHO](docs/en/layout-pncateho.md) | `-DDEFINE=NIZKOTENO_PNCATEHO` | Standalone Russian ЙЦУКЕН chorded layout adapted from QMK |
| [T8](docs/en/layout-t8.md) | `-DDEFINE=NIZKOTENO_T8` | Predictive Russian T8 input with dictionary and S1 ranking |
| Language Model | `-DDEFINE=NIZKOTENO_LANGUAGE_MODEL` | Experimental PNCATEHO completion and correction (S1/S2) |

## Flash Storage

The T8 and language-model modules configure dedicated VIA/Vial journal banks in flash via `dmk_rp_configure_vial_storage` (counting 4 KiB sectors backwards from the end of flash). When a journal is empty, the firmware starts with its compiled keymap. See [Flash storage](docs/en/build.md#flash-storage) for exact sector offsets.

## Licensing

The DMK repository is licensed under [MIT](../../LICENSE). Nizkoteno builds that bundle dictionaries, corpora-derived tables, or S1/S2 neural weights and inference code are subject to additional third-party terms. Review [T8 & model licensing](docs/en/t8-licensing.md) before publishing or distributing UF2 builds.
