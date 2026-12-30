# Building Nizkoteno

See the [DMK build guide](../../../../docs/en/build.md) for toolchain setup.

## Nizkoteno layouts

Nizkoteno targets RP2040. The keyboard config selects it automatically. Use one profile per build directory. Omitting the profile flag selects the default layout.

| Profile | CMake definition | Build inputs |
| --- | --- | --- |
| [Default](layout-default.md) | `-DDEFINE=NIZKOTENO_DEFAULT` | Standard DMK toolchain |
| [PNCATEHO](layout-pncateho.md) | `-DDEFINE=NIZKOTENO_PNCATEHO` | Standard DMK toolchain |
| [T8](layout-t8.md) | `-DDEFINE=NIZKOTENO_T8` | Python 3, Russian dictionary, Russian INT8 S1 `.mks1` weights |

```sh
cmake -S . -B build/nizkoteno-default -DKEYBOARD=nizkoteno \
  -DDEFINE=NIZKOTENO_DEFAULT
cmake --build build/nizkoteno-default

cmake -S . -B build/nizkoteno-pncateho -DKEYBOARD=nizkoteno \
  -DDEFINE=NIZKOTENO_PNCATEHO
cmake --build build/nizkoteno-pncateho

cmake -S . -B build/nizkoteno-t8 -DKEYBOARD=nizkoteno \
  -DDEFINE=NIZKOTENO_T8 \
  -DNIZKOTENO_DICTIONARY=/path/to/ru-400k.combined.gz \
  -DNIZKOTENO_S1_WEIGHTS=/path/to/s1-russian.mks1 \
  -DNIZKOTENO_DICTIONARY_WORDS=400000 -DPICO_FLASH_SIZE_BYTES=16777216
cmake --build build/nizkoteno-t8
```

Set `PICO_FLASH_SIZE_BYTES` to the physical flash capacity. The example assumes a 16 MiB board. T8 defaults to 400,000 forms and produces `nizkoteno_t8_via.json` under its build directory. Lower the word limit if necessary to fit the target. Review [licensing](t8-licensing.md) before publishing the result.

For experimental PNCATEHO completion and correction, select `-DDEFINE=NIZKOTENO_LANGUAGE_MODEL` in a separate build directory. Provide `NIZKOTENO_DICTIONARY` and optionally set `NIZKOTENO_DICTIONARY_WORDS` (default 30,000). For neural ranking, provide either `NIZKOTENO_S1_WEIGHTS` or `NIZKOTENO_S2_WEIGHTS`. `-DNIZKOTENO_S1_FULL_COMPLETION=ON` requires S1. Import the generated `nizkoteno_language_model_via.json` to configure completion and correction.

## Flash storage

The T8 and language-model modules select their own VIA/Vial journal banks through `dmk_rp_configure_vial_storage`. Bank start offsets count 4 KiB sectors backwards from the end of flash. T8 uses offsets 12 and 14. The language-model profile uses offsets 8 and 10 and stores completion and correction settings in a separate journal at offsets 11 and 12. These profiles start with their compiled keymap when their journal is empty.

## Piezo and USB MIDI

Build the piezo profile with `./build_all.sh -b nizkoteno -d PIEZO`. Connect a passive piezo between J2 pin 2 (GPIO29) and J2 pin 10 (GND), with a series resistor on GPIO29. [Murata direct-drive guidance](https://www.murata.com/support/faqs/sound/sounder/char/sch0001) Override `PIEZO_PIN` in the build definitions to use a different PWM-capable pin. The default maximum PWM duty is 50%, configurable with `PIEZO_DUTY_PERCENT`.

Keys 1–8 send C3, D3, E3, F3, G3, A3, B3, and C4 over MIDI. Hold key 9 for one octave down or key 10 for one octave up. If both are held, the upper layer takes precedence. USB MIDI sends Note On and Note Off for key presses and releases. Incoming USB MIDI notes also play on the piezo. The piezo plays one note at a time and returns to the most recently held note on release. RGB shows the sounding note when it matches a key on the current layer and indicates the active octave shift.

The PKM11-4A0 is rated near 4 kHz. The default `PIEZO_OCTAVE_SHIFT=0` gives the piezo the same pitch as the MIDI note. A higher shift raises the piezo pitch while preserving USB MIDI note numbers. RGB uses the measured strip order in `RGB_MAP`.

The piezo profile uses its own VIA/Vial journal at sector offsets 16 and 18.
