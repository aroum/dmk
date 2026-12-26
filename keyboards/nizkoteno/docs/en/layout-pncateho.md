# Nizkoteno PNCATEHO layout

The standalone profile adapts the [PNCATEHO QMK default keymap](https://github.com/aroum/PNCATEHO/tree/master/firmware/QMK/pncateho) to DMK. Select Russian ЙЦУКЕН on the host. Position names are the USB keys used by the upstream chord table.

| Row | Column 1 | Column 2 | Column 3 | Column 4 | Column 5 |
| --- | --- | --- | --- | --- | --- |
| Top | B / И | F / А | T / Е | J / О | |
| Middle | H / Р | C / С | N / Т | Y / Н | |
| Bottom | | | | X / Backspace | S / Space |

Hold X for navigation, S for Shift, B for numbers, J for symbols, H for math, or Y for lighting. Tap two positions together to enter other letters. For example, J+B sends USB D (В in ЙЦУКЕН), Y+H sends K (Л), and J+T sends G (П).

| Layer | Top row | Middle row | Bottom right |
| --- | --- | --- | --- |
| Navigation | Left · Down · Up · Right | One-shot GUI · Alt · Ctrl · Esc | Disabled · Space/Shift |
| Numbers | Disabled · 4 · 5 · 6 | = · 1 · 2 · 3 | Keypad decimal · Space/Shift |
| Symbols | / · & · ! · Disabled | @ · ^ · $ · Backslash | Backspace · Space/Shift |
| Math | Num Lock · * · ( · + | Right Shift · Keypad divide · ) · - | Backspace · Space/Shift |
| Lighting | Brightness up · Hue up · Next · Next | Brightness down · Hue down · Previous · Disabled | Default layer action · Space/Shift |

On the base layer, S+X sends Enter. On navigation, T+F sends Tab, N+C toggles Caps Lock, Y+N sends Delete, and C+H sends Insert. For the full implemented chord table, see [pncateho_chords.def](../../modules/language_model/pncateho_chords.def). The lighting row lists assigned DMK keycodes. Actual RGB effects depend on the firmware lighting backend. QMK-specific macro behavior can differ.

The optional language-model profile has its own base and layer mapping.

| Language model | Column 1 | Column 2 | Column 3 | Column 4 | Column 5 |
| --- | --- | --- | --- | --- | --- |
| Bottom | | | | Space / Shift | Backspace / Symbols |

Press both bottom keys together to send Tab. See [build flags](build.md#nizkoteno-layouts).
