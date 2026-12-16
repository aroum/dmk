# DMK Firmware Documentation

Welcome to the **DMK** documentation.

**Language / Язык:** [English](README.md) | [Русский](../ru/README.md)

---

## Documentation Topics

1. **[Configuration (`config.h`)](config.md)**\
   Keyboard configuration, USB VID/PID, cross-platform MCU support (RP2040, RP2350, Milandr, nRF52840, Baikal), RGB lighting, encoders, and status LEDs.

2. **[Pins & Ports (`pins.md`)](pins.md)**\
   Pin assignment rules, port naming conventions for all supported microcontrollers, matrix and direct wiring.

3. ⌨**[Keycodes Reference (`keycodes.md`)](keycodes.md)**\
   Complete keycode reference: basic keys, modifiers, system keys, media keys, and advanced functions.

4. **[Keymaps & Layers (`keymap.md`)](keymap.md)**\
   Layer switching (`MO`, `TO`, `TG`, `DF`, `OS`), [Hold-Tap](keymap.md#hold-tap), macros, and chords (combos).

5. **[Modules (`modules.md`)](modules.md)**\
   External modules, lifecycle hooks (`hooks.h`), HAL APIs (GPIO, SPI, I2C, Analog, USB), displays (U8g2 OLED, Sharp Memory LCD), and sensor/input drivers.

6. **[MIDI (`midi.md`)](midi.md)**\
   USB MIDI device configuration: sending notes, control change (CC), Pitch Bend, and channel switching.

7. **[Building Firmware (`build.md`)](build.md)**\
   Compiling firmware via `build_all.sh` / `build_all.ps1`, toolchain setup (CMake, Ninja, GCC ARM), and GitHub Actions CI.

8. **[Vial / VIA Integration (`vial.md`)](vial.md)**\
   Generating `vial.json`, dynamic EEPROM/Flash keymaps, security unlock, and layout definitions.

9. **[DMK Interactive Assistant (`dia.md`)](dia.md)**\
   Browser WebHID configurator (`tools/dia.html`) for [VIA/Vial](vial.md), live key travel, guided per-key calibration, and [Rapid Trigger](modules.md#5-custom-matrix-drivers-hall-effect-rapid-trigger-mux-trackballs) controls.

---

## Keyboard-Specific Documentation

For some keyboards that use complex modules, separate documentation is available in `keyboards/<name>/docs/en/` (for example, `hhkb_pro` or `hhkb_studio`). Reading it alongside the main documentation is also recommended.

- **HHKB Professional (`hhkb_pro`):** [Overview](../../keyboards/hhkb_pro/README.md) · [Install](../../keyboards/hhkb_pro/docs/en/install.md) · [Models](../../keyboards/hhkb_pro/docs/en/models.md) · [Hardware](../../keyboards/hhkb_pro/docs/en/hw.md) · [Build](../../keyboards/hhkb_pro/docs/en/build.md) · [Config](../../keyboards/hhkb_pro/docs/en/config.md) · [VIA/DIA](../../keyboards/hhkb_pro/docs/en/via.md) · [Debug](../../keyboards/hhkb_pro/docs/en/debug.md) · [Backup & Restore](../../keyboards/hhkb_pro/docs/en/backup-restore.md)
- **HHKB Studio (`hhkb_studio`):** [Overview](../../keyboards/hhkb_studio/README.md) · [Install](../../keyboards/hhkb_studio/docs/en/install.md) · [Models](../../keyboards/hhkb_studio/docs/en/models.md) · [Hardware](../../keyboards/hhkb_studio/docs/en/hw.md) · [Build](../../keyboards/hhkb_studio/docs/en/build.md) · [Config](../../keyboards/hhkb_studio/docs/en/config.md) · [VIA/DIA](../../keyboards/hhkb_studio/docs/en/via.md) · [Debug](../../keyboards/hhkb_studio/docs/en/debug.md) · [Backup & Restore](../../keyboards/hhkb_studio/docs/en/backup-restore.md)
- **Kabarga (`kabarga`):** [Overview](../../keyboards/kabarga/README.md)
- **Le Capybara (`le_capybara`):** [Overview](../../keyboards/le_capybara/README.md)
- **Magneteno (`magneteno`):** [Overview](../../keyboards/magneteno/README.md)

---

**[DMK Config Wizard (Web Editor)](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/editor/wizard.html)**
