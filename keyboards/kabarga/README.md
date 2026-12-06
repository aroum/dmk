**Language / Язык:** [English](README.md) | [Русский](README_ru.md)

---

# Kabarga Keyboard

The **Kabarga** is an ergonomic split/monoblock mechanical keyboard powered by DMK Firmware. It supports multiple microcontroller architectures in the Pro Micro footprint, including **Baikal BE-U1000** (RISC-V), **nRF52840**, **Milandr K1986BE92FI**, and **RP2040/RP2350**.

---

## Hardware Revisions

There are three hardware revisions of the Kabarga PCB with differing matrix layouts, key counts, and backlight capabilities:

| Feature                            | Standard (Classic)                              | Kabarga CE (Community Edition)                            | Kabarga Mini                                     |
| :--------------------------------- | :---------------------------------------------- | :-------------------------------------------------------- | :----------------------------------------------- |
| **Layout**                         | 6 columns (42 keys)                             | 6 columns (42 keys)                                       | **5 columns (36 keys)**                          |
| **Row Pins (7 rows)**              | `{PM_21, PM_20, PM_19, PM_1, PM_0, PM_2, PM_3}` | `{PM_0, PM_3, PM_2, PM_21, PM_20, PM_19, PM_18}`          | `{PM_0, PM_2, PM_3, PM_21, PM_20, PM_18, PM_19}` |
| **Col Pins**                       | `{PM_9, PM_8, PM_7, PM_6, PM_5, PM_4}`          | `{PM_9, PM_8, PM_7, PM_6, PM_5, PM_4}`                    | `{PM_9, PM_8, PM_7, PM_6, PM_5, PM_4}`           |
| **Pin `PM_1` (Pro Micro D1 / TX)** | Used for Matrix Row 3                           | Freed from matrix, used for **RGB Backlight** (`RGB_PIN`) | Unused                                           |
| **RGB Underglow/Backlight**        | Not available                                   | **42 WS2812 LEDs** on `PM_1`                              | Not available                                    |
| **Build Flag Required**            | None (default)                                  | `-d CE` (`--define CE`)                                   | `-d MINI` (`--define MINI`)                      |
| **Binary Suffix**                  | `dmk_kabarga_<mcu>`                             | `dmk_kabarga_<mcu>_ce`                                    | `dmk_kabarga_<mcu>_mini`                         |

> [!WARNING]
> If you flash a Kabarga CE board with firmware built **without** `-d CE`:
>
> 1. RGB lighting will be completely compiled out (`NO_RGB`), appearing as disabled ("All Off", brightness 0) in Vial.
> 2. `PM_1` will be driven as a matrix row line instead of WS2812 data, preventing the LEDs from turning on.

---

## Building Firmware

### 1. Kabarga CE (with RGB Backlight)

To compile for the CE revision with RGB enabled, you **must pass the `-d CE` flag**:

```bash
# Build for Baikal BE-U1000:
./build_all.sh -c -b kabarga --mcu baikal -d CE

# Build for nRF52840:
./build_all.sh -c -b kabarga --mcu nrf52840 -d CE

# Build for RP2040:
./build_all.sh -c -b kabarga --mcu rp2040 -d CE
```

The resulting binary will be placed at:

- `build/dmk_kabarga_<mcu>_ce.uf2` / `.bin` / `.hex` (e.g., `build/dmk_kabarga_baikal_ce.uf2`; for `nrf52840`, `.uf2` is generated with `--uf2` or `-u`)

### 2. Standard (Classic) Kabarga

To compile for the classic PCB revision without RGB:

```bash
./build_all.sh -c -b kabarga --mcu baikal
```

The resulting binary will be placed at:

- `build/dmk_kabarga_baikal.uf2`

### 3. Kabarga Mini (5 columns, 36 keys, no RGB)

Pass the `-d MINI` flag (or uncomment `#define MINI` in [`keyboards/kabarga/config.h`](config.h)):

```bash
./build_all.sh -c -b kabarga --mcu nrf52840 -d MINI
```

The resulting binary will be placed at:

- `build/dmk_kabarga_nrf52840_mini.hex` (or `.uf2` when built with `--uf2` / `-u`)

VIA/Vial automatically switches to the 5-column layout (`VIA_FIXED_LAYOUT_OPTIONS = 1U`).

---

## Flashing Instructions (Baikal BE-U1000)

1. Put the board into bootloader mode (double-click Reset or hold Boot and press Reset).
2. The mass storage drive `BAIKAL_LI` will mount on your system.
3. Copy the compiled `.uf2` file:
   ```bash
   cp build/dmk_kabarga_baikal_ce.uf2 /Volumes/BAIKAL_LI/
   ```
4. The board will automatically flash, unmount the volume, and reboot into DMK firmware.

---

## Configuration Options

In [`keyboards/kabarga/config.h`](config.h):

- `RGB_LIMIT_VAL`: Clamps peak brightness (0–255) for all 42 WS2812 LEDs to keep thermal dissipation low on onboard regulators. Default is `60`.
- `TAPPING_TERM_DEFAULT`: Configures hold-tap timing (default `220` ms).
- `vial.json` / `via.json`: Layout definitions for real-time keymap and underglow editing via [Vial GUI](https://get.vial.today/) or [VIA](https://www.usevia.app/) (for VIA v3, build with `-d VIA_V3`; CI builds also pass `POWER_SAVING_ENABLED=1`).

---

## Layer Indication LEDs

The Kabarga board features 4 onboard status LEDs (`PM_15`, `PM_14`, `PM_16`, `PM_10`) handled automatically by the [`modules/layer_leds`](modules/layer_leds/) module:

- **Layer 0**: LED 1 (`PM_15`) ON.
- **Layer 1**: LED 2 (`PM_14`) ON.
- **Layer 2**: LED 3 (`PM_16`) ON.
- **Layer 3**: LED 4 (`PM_10`) ON.

Only one LED is active at a time to clearly indicate the currently active keyboard layer.
