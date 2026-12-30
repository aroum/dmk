**Language:** [English](build.md) | [Русский](../ru/build.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Build

Run builds from the repository root. DMK supports building for all HHKB lineups: Classic, Classic Type-S, Hybrid, and Hybrid Type-S (both 60-key ANSI and 69-key JIS).

## Compiler Version

HHKB CI builds with **Arm GNU Toolchain 15.3.Rel2 (GCC 15.3.1)** from the [official Arm release](https://gitlab.arm.com/tooling/gnu-toolchains-for-arm/-/blob/releases/15.3.rel2/README.md) with SHA256 verification. Use the same version locally and put its `bin` directory first in `PATH`. Verify with `arm-none-eabi-gcc --version`; pass `-c` when switching compilers. HHKB uses normal `-Os` without LTO. Older compiler versions may exceed Hybrid's 64 KiB Bank 2 limit even if the selected version fits.

## Build Commands

### 1. HHKB Pro Classic and HHKB Pro Classic Type-S

```bash
# Classic (ANSI 60-key):
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC

# Classic Type-S (ANSI 60-key):
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC_TYPE_S

# Classic Type-S JIS (69-key):
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC_TYPE_S,HHKB_JIS
```

PowerShell (Windows):

```powershell
.\build_all.ps1 -Keyboard hhkb_pro -Define HHKB_CLASSIC
.\build_all.ps1 -Keyboard hhkb_pro -Define HHKB_CLASSIC_TYPE_S
.\build_all.ps1 -Keyboard hhkb_pro -Define HHKB_CLASSIC_TYPE_S,HHKB_JIS
```

### 2. HHKB Pro HYBRID and HHKB Pro HYBRID Type-S

For Hybrid, a raw STM32 binary with SPI protocol support for Nordic nRF52832 is built:

```bash
# Hybrid / Hybrid Type-S (ANSI 60-key):
./build_all.sh -b hhkb_pro -d HHKB_HYBRID -c

# Hybrid / Hybrid Type-S JIS (69-key):
./build_all.sh -b hhkb_pro -d HHKB_HYBRID,HHKB_JIS -c
```

PowerShell (Windows):

```powershell
.\build_all.ps1 -Keyboard hhkb_pro -Define HHKB_HYBRID -Clean
.\build_all.ps1 -Keyboard hhkb_pro -Define HHKB_HYBRID,HHKB_JIS -Clean
```

After building, package the binary over an official PFU firmware with `keyboards/hhkb_pro/tools/patch_hybrid_hfb.py` (see [Hybrid Firmware Patching (Python CLI)](#hybrid-firmware-patching-python-cli)).

STM32L072 is selected via `DEFAULT_MCU` in keyboard config, so no MCU flag is needed. The output directory contains both a PFU `.hfb` container and a raw Bank 2 `.bin`; building does not flash the keyboard.

### Hybrid Build Output and Next Step

The commands above compile only the open STM32 image: `build/hhkb-pro-script/dmk_hhkb_pro_stm32l072.bin`. Use `HHKB_HYBRID` for ANSI/Type-S and `HHKB_HYBRID,HHKB_JIS` for JIS/Type-S JIS (there is no separate Type-S flag for Hybrid). Build variants one at a time since they share the output directory.

Alternatively, [GitHub Actions](#github-actions-and-releases) publishes `dmk-hhkb-hybrid-ansi-stm32` and `dmk-hhkb-hybrid-jis-stm32` with the `.bin` files, HTML patcher, and `via.json`. Ready-to-flash patched Hybrid HFBs are not distributed because they include proprietary Nordic firmware.

Download the matching official PFU update yourself and create the `.hfb` via [HTML patching and browser install](#hybrid-local-patching). Local packaging is required even for CI binaries. Neither building nor patching writes to the keyboard.

Classic JIS and Hybrid JIS enable `HHKB_SCAN_JIS_PACKED` by default. Hybrid JIS also enables `HHKB_SCAN_ROW_ORDER` and `HHKB_SCAN_USB_FAST`. See [Scan Timing and Diagnostics](config.md#scan-timing-and-diagnostics) for overrides and measurements.

## Classic USB MIDI

Enable USB MIDI with `HHKB_MIDI` on Classic and Classic Type-S. Add `HHKB_JIS` for JIS. The default Hybrid firmware has insufficient free flash in its 64 KiB Bank 2, so `HHKB_MIDI` is enabled only for Classic models.

```sh
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC,HHKB_MIDI -c
./build_all.sh -b hhkb_pro -d HHKB_CLASSIC_TYPE_S,HHKB_JIS,HHKB_MIDI -c
```

Press **Fn + Space** to switch between the normal and MIDI base layers. MIDI replaces the third and fourth factory layers. A saved typing layout on layers 2 and 3 falls back to the factory MIDI bindings while MIDI mode is active. VIA settings stay saved. Use the [standard VIA definition](../../via.json) with the MIDI firmware. The [DLE project](../../hhkb_professional_classic_midi.dmk.json) shows the ANSI and JIS MIDI bindings.

### Installing a piezo sounder

Almost any passive piezo sounder that fits inside the case will work with the MIDI build. Unplug USB before soldering.

- Connect the **red lead** to STM32 `PB4` (`TIM3_CH1`, the PWM output). The photo shows the solder point to the left of the empty `MD1` Bluetooth footprint. Before soldering, check continuity to `MD1` pad 26 and `PB4`.
- Connect the **black lead** to ground (`GND`). The photo shows the center pad of `MD1`. Check continuity to board ground before soldering.

A **0.5–1.2 kΩ** resistor in series with the red lead is recommended. A passive piezo usually works without it.

![PB4 red lead and GND black lead solder points on the Classic board](../images/classic-piezo-wiring.jpg)

Place the sounder in the open recess beside the board edge, as shown. Route the wires along the edge so the case does not pinch them. After testing the sound, secure the wires near the solder joints with hot glue.

![Piezo sounder in the Classic case recess with wires routed along the board](../images/classic-piezo-placement.jpg)

The piezo plays local and incoming USB MIDI notes. Pitch Bend shifts the sounding note by up to two semitones in either direction. The piezo tracks one bend channel per source and keeps the local and USB values independent.

## Key overrides

Add `HHKB_KEY_OVERRIDES` to the model flags to enable Key Overrides. Load the generated `build/hhkb-pro-script/via-overrides.json` in VIA or DIA. For example, for Hybrid ANSI:

```bash
./build_all.sh -b hhkb_pro -d HHKB_HYBRID,HHKB_KEY_OVERRIDES -c
```

Local builds omit Key Overrides by default and use the base `keyboards/hhkb_pro/via.json` definition. Official Pro builds pass `HHKB_KEY_OVERRIDES` and package the extended definition as `via.json`.

Open **HHKB Settings → Key Overrides**. All 16 rules start disabled. In DIA, choose **Add rule** to edit a row. In VIA, choose the modifiers for a rule to reveal its layer, input and output fields. For example, choose layer 0, B, Arrow Left and Ctrl. Either Ctrl works. Ctrl+Shift+B requires a separate rule. Set **Modifiers** to **Disabled** to turn a rule off.

The first matching rule wins. The active layer and the resolved HID key are checked on press. For example, a transparent B on layer 2 uses layer 2 rules. The output is held without modifiers until release. Pressing an unrelated shortcut ends held overrides to restore the modifiers. Only ordinary keyboard usages are supported.

The rules share the compressed settings snapshot with the keymap and calibration. They use 64 bytes of padding. If less than 64 bytes remain and any rule is enabled, the storage status reports **Full: not saved** and the last saved snapshot stays intact. With all rules disabled, the keyboard can save the other settings and omit the disabled rules’ selections.

A shortcut already in progress takes priority over an override. The hook identifies keys by HID usage, so avoid holding two positions mapped to the same input at once. The HHKB settings reset clears rules together with the keymap and calibration. The standard VIA EEPROM reset preserves the HHKB rules.

## Generating VIA/DIA and Vial Layouts

`keyboards/hhkb_pro/via.json` is the single physical geometry source for ANSI and JIS key widths, offsets, and the stepped JIS Enter key. Edit that file when adjusting the layout while keeping matrix coordinates aligned with `config.h`.

During an HHKB build, `keyboards/hhkb_pro/tools/generate_vial.py` generates a compact `vial.json` in the build directory, which is then compressed into `vial_generated.h`. Geometry is preserved intact; VIA/DIA menus and custom keycodes are excluded as before. Editing the source JSON updates both outputs automatically. The generic `tools/vial/generate_json.py` script only generates a grid matrix from `config.h` and is not used for HHKB's physical layout.

To refresh the checked-in compact definition without building or flashing:

```bash
python3 keyboards/hhkb_pro/tools/generate_vial.py keyboards/hhkb_pro/via.json keyboards/hhkb_pro/vial.json
```

HFB container formats and CRC-16/MCRF4XX checksums are documented in [Before Flashing](install.md#before-flashing), and Bank 2 Flash/RAM usage in [Configuration](config.md#flash-and-ram-usage).

## GitHub Actions and Releases

Pre-built firmware and binaries are published on [GitHub Releases](https://github.com/aroum/dmk/releases) and in CI artifacts:

- **Classic models:** ready-to-flash `.hfb` containers (`AHHX01`, `AHHS01`, `AHKS01`).
- **Hybrid models:** open STM32 binaries (`dmk_hhkb_pro_stm32l072.bin` for ANSI and JIS), [HTML patcher](../../tools/hhkb_pro-flasher-patcher.html), and `via.json`.

[Workflow Build Firmware](../../../../.github/workflows/build_test.yml) runs on `push` and `pull_request` to `main`/`master` and can be triggered manually via **Actions → Build Firmware → Run workflow**. Download the matching archive under **Artifacts**:

| CI Artifact                      | Model                           | PFU Model | HFB Version              | Contents                          |
| -------------------------------- | ------------------------------- | --------- | ------------------------ | --------------------------------- |
| `dmk-hhkb-classic-classic-via.hfb` | HHKB Pro Classic (ANSI)       | `AHHX01`  | `A4.50`                  | Ready `.hfb` and `via.json`       |
| `dmk-hhkb-classic-type-s-via.hfb`  | HHKB Pro Classic Type-S (ANSI)| `AHHS01`  | `A8.50`                  | Ready `.hfb` and `via.json`       |
| `dmk-hhkb-classic-type-s-jis-via.hfb` | HHKB Pro Classic Type-S JIS| `AHKS01`  | `A9.50`                  | Ready `.hfb` and `via.json`       |
| `dmk-hhkb-hybrid-ansi-stm32`     | HHKB Pro HYBRID / Type-S (ANSI) | `AHUX01`  | `A0.50` (after patching) | `.bin`, HTML patcher, `via.json`  |
| `dmk-hhkb-hybrid-jis-stm32`      | HHKB Pro HYBRID / Type-S JIS    | `AHJX01`  | `A2.50` (after patching) | `.bin`, HTML patcher, `via.json`  |

Each archive also includes [via.json](../../via.json) for loading the custom menu in VIA/DIA.

<a id="why-hybrid-patching-is-required"></a>
<a id="hybrid-local-build"></a>

## Why Hybrid Firmware Patching Is Required

Unlike HHKB Classic, where the update targets only STM32, the official HHKB Hybrid update (`HHKB800_FW_A048.hfb`, 282,672 bytes) is a **composite dual-chip container**:

1. First 64 KB (`0x0004–0x10003`) — main STM32 controller firmware (Bank 2).
2. Remaining ~216 KB — update image with its own header for **Nordic nRF52832** (SoftDevice + BLE application).

### Why Ready-Made Hybrid DMK HFB Releases Cannot Be Distributed

Because the second section contains proprietary PFU Bluetooth firmware, distributing a compiled Hybrid `.hfb` would infringe manufacturer copyright. The DMK repository contains open-source code only, without proprietary binary blobs.

### Why a "Clean" CI Image Did Not Work (Attempt Without Stock Blobs)

During development, building a standalone clean update image in GitHub Actions was tested:

- The STM32 section was filled with open-source DMK code.
- The nRF52832 section was filled with intentionally invalid/dummy data and mismatched CRC16/MD5.

**Expected behavior:** the Nordic nRF52832 bootloader would reject the invalid Bluetooth image and keep its factory firmware, while STM32 would update to DMK.

**Actual hardware test result on a physical Hybrid board:**

1. The nRF52832 bootloader validates the staging area (7-word header, CRC16, MD5), detects the mismatch, and **safely preserves the factory BLE firmware**.
2. However, the update is orchestrated by **STM32 Bank 1**, which queries Nordic over SPI during `commandE3`.
3. Receiving an error/rejection from Nordic, **STM32 Bank 1 rejects the entire update**: it clears temporary data, does not set the valid boot flag in EEPROM (`0x08080360 = 1`), and refuses to jump to DMK in Bank 2.

Thus, a clean HFB without a valid nRF52832 image cannot be booted by the stock bootloader via the standard path.

### The Only Proven Working Solution — Local Patching

To satisfy Bank 1 validation without redistributing proprietary nRF52832 code, local patching tools ([hhkb_pro-flasher-patcher.html](../../tools/hhkb_pro-flasher-patcher.html) or `keyboards/hhkb_pro/tools/patch_hybrid_hfb.py`) are used:

1. Download the official update from [PFU downloads](https://happyhackingkb.com/download/) (`HHKB800_FW_A048.hfb` for ANSI or `HHKB820_FW_JP_A249.hfb` for JIS).
2. The patcher takes the open DMK binary (`dmk_hhkb_pro_stm32l072.bin`), replaces **only the first 64 KB STM32 section**, leaves the valid factory nRF52832 section untouched, and recalculates outer container checksums.
3. Because the nRF52832 image remains valid, Bank 1 completes the update and boots DMK.

<a id="hybrid-local-patching"></a>

### Hybrid: Local HTML Patching and Browser Flashing

Download [hhkb_pro-flasher-patcher.html](../../tools/hhkb_pro-flasher-patcher.html) and open it in a Chromium-based browser. Patching works offline. The Flash keyboard tab uses WebHID with a device permission prompt. Some browsers require serving the page via localhost. Re-select the PFU interface after the recovery reboot. Keep DIP 6 OFF. Transfer errors stop the update and appear in the log.

For **Hybrid and Hybrid Type-S**, this HTML page prepares the update without Python:

1. Open the **Hybrid patching** tab. Download `HHKB800_FW_A048.hfb` (ANSI) from [PFU ANSI downloads](https://happyhackingkb.com/download/) or `HHKB820_FW_JP_A249.hfb` (JIS) from [PFU JIS downloads](https://happyhackingkb.com/jp/download/).
2. Select that file in **Original PFU update (.hfb)** and the matching DMK `.bin` in **DMK STM32 firmware (.bin)**. Verify the displayed model and version, then click **Patch and download**. Processing is completely local.
3. Open **Flash keyboard**, select the downloaded `.hfb`, and click **Connect and flash** (or use [HHKB Keymap Tool](https://happyhackingkb.com/download/) / `hhkb_flasher.py` as described in the [Install Guide](install.md)).

The **Hybrid patching** tab accepts only official Hybrid ANSI A0.48 or JIS A2.49 HFBs (verifying both CRCs, version, and SHA-256). A current DMK `.bin` with embedded model/version metadata is required; model or layout mismatches block patching.

### Theoretical Alternative: Multi-Stage Workaround Without Patching

Theoretically, clean DMK images could work without local patching by patching the nRF52832 status check inside Bank 1 via a 4-step process:

1. **Step 1 (Temporary firmware):** Flash a dummy valid nRF52832 image so Bank 1 boots temporary STM32 code in Bank 2, which patches Bank 1's nRF52832 status check to always succeed.
2. **Step 2 (Restore Bluetooth):** Flash the official PFU update to restore factory nRF52832 firmware.
3. **Step 3 (Install clean DMK):** Flash clean DMK with an invalid nRF52832 section; nRF52832 preserves factory BLE firmware while patched Bank 1 boots DMK.
4. **Step 4 (Rollback):** Entering recovery via DIP 6 restores Bank 1's original check.

> [!CAUTION]
> **Critical risk:**
> Factory Bank 1 is the **only hardware-protected USB recovery path**. A power loss or addressing error while modifying Bank 1 in Step 1 would leave the keyboard unable to enumerate over USB, requiring full disassembly and SWD recovery. Local patching remains vastly simpler and safer.

## Hybrid Firmware Patching (Python CLI)

You need the exact factory file `HHKB800_FW_A048.hfb` from [HHKB downloads](https://happyhackingkb.com/download/) (expected SHA-256: `635b995eb5a15aa50c2cedc60da7d8998fcca8285a09d41d984c07fffcaf9d43`). Store originals and outputs in `keyboards/hhkb_pro/local/` (gitignored).

From the repository root:

```bash
mkdir -p keyboards/hhkb_pro/local
# Place HHKB800_FW_A048.hfb in keyboards/hhkb_pro/local/ first.
./build_all.sh -b hhkb_pro -d HHKB_HYBRID -c
python3 keyboards/hhkb_pro/tools/patch_hybrid_hfb.py \
  build/hhkb-pro-script/dmk_hhkb_pro_stm32l072.bin \
  keyboards/hhkb_pro/local/HHKB800_FW_A048.hfb \
  keyboards/hhkb_pro/local/dmk_hybrid.hfb
```

For **Hybrid JIS**, add `HHKB_JIS` to the build flags and pass `--layout jis` with `HHKB820_FW_JP_A249.hfb`. The patcher preserves `AHJX01` and sets `A2.50` (`AHUX01 / A0.50` for ANSI).

[patch_hybrid_hfb.py](../../tools/patch_hybrid_hfb.py) verifies the original hash, size, and Bank 2 vector table, replaces only the 64 KiB STM32 app, pads with `FF`, and recalculates both CRCs while preserving nRF52832. Existing output files are not overwritten. **Verified on physical HHKB Hybrid hardware.**

Rapid Trigger and 16 MHz ADC are available in all HHKB builds; Rapid Trigger and oversampling are configured at runtime in VIA/DIA.
