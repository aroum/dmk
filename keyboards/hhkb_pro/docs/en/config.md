**Language:** [English](config.md) | [Русский](../ru/config.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [MIDI](midi.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Configuration

## Build Defines

Pass comma-separated defines to `./build_all.sh -b hhkb_pro -d ...` or `cmake -DDEFINE=...`. See the [Build Guide](build.md) for full command examples.

### Model and Layout

| Flag                  | Purpose                                                                                                             |
| --------------------- | ------------------------------------------------------------------------------------------------------------------- |
| `HHKB_CLASSIC`        | Wired Classic (default when no model flag is specified)                                                             |
| `HHKB_CLASSIC_TYPE_S` | Wired Classic Type-S and its update container                                                                       |
| `HHKB_HYBRID`         | Hybrid or Hybrid Type-S (enables SPI link to Nordic, Bluetooth, and power management)                               |
| `HHKB_JIS`            | 69-key Japanese matrix and layout — for `HHKB_CLASSIC_TYPE_S` and `HHKB_HYBRID` only (omitted = 60-key ANSI layout) |

### Scan Timing and Diagnostics

#### Defaults

| Flag                            | Default          | Description                                                                                            |
| ------------------------------- | ---------------- | ------------------------------------------------------------------------------------------------------ |
| `HHKB_SOF_LOCK`                 | `1`              | Locks scan phase to USB frames (`0` disables)                                                          |
| `HHKB_SOF_MARGIN_US`            | `150`            | Timing margin before USB frame in microseconds                                                         |
| `HHKB_RT_REBUILD_KEYS_PER_SCAN` | `2`              | Limits RT threshold cache entries rebuilt per scan (`0` rebuilds all at once)                          |
| `HHKB_SCAN_JIS_PACKED`          | `1` (JIS)        | Packed row order and `-Os` for JIS scanner (takes precedence over `HHKB_SCAN_ROW_ORDER`; no-op on ANSI)|
| `HHKB_SCAN_ROW_ORDER`           | `1` (Hybrid JIS) | Scans only populated JIS rows in original order (no-op on ANSI)                                        |
| `HHKB_SCAN_USB_FAST`            | `1` (Hybrid JIS) | Skips timer reads only needed for AUTOFF when polling with AUTOFF disabled                             |

#### Diagnostic and Experimental Scanner Flags

| Flag                        | Default              | Description                                                                                                                                                                                                                                |
| --------------------------- | -------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `HHKB_SCAN_DIAGNOSTICS`     | Enabled in `config.h`| Compiles timing counters (presence-checked; remove from `config.h` to omit)                                                                                                                                                                |
| `HHKB_SCAN_PHASE_PROFILE`   | `0`                  | Profiles scan phases at `R2 C0` (`[SCAN_PHASE]` when Polling Rate Diagnostics is enabled)                                                                                                                                                  |
| `HHKB_SCAN_WAKE_PROFILE`    | `0`                  | Measures delay from TIM2 trigger to matrix start/end. Requires `HHKB_SCAN_DIAGNOSTICS=1` and `HHKB_SOF_LOCK=1`. Outputs `[WAKE]` instead of `[LAT]` when Polling Rate Diagnostics is on. On USB, 1 tick = 0.25 µs. Enabled in CI Hybrid JIS.|
| `HHKB_SCAN_SLOT_PROFILE`    | `0`                  | Profiles row/column transitions (`1` or `2`, outputs `[SLOT]`)                                                                                                                                                                             |
| `HHKB_SCAN_MODE_SPLIT`      | `0`                  | Separate scan loops for normal ADC and AUTOFF                                                                                                                                                                                              |
| `HHKB_SCAN_EARLY_DISCHARGE` | `0`                  | Starts discharging the next position immediately after releasing the current row                                                                                                                                                           |

#### Hybrid JIS Cycle Comparison

Estimated cycles at 32 MHz on a warm idle USB scan (Arm GNU 15.3.Rel2, median of nine scans, diagnostics on, PFU off; negative = savings). For the **Hybrid JIS defaults** row, the baseline is a build **without** the three optimization flags (`HHKB_SCAN_JIS_PACKED=0`, `HHKB_SCAN_ROW_ORDER=0`, `HHKB_SCAN_USB_FAST=0`) with PFU on — negative values show the savings from the enabled defaults:

| Build                         | Δ cycles, RT off | Δ cycles, RT on |
| ----------------------------- | ---------------: | --------------: |
| `HHKB_SCAN_EARLY_DISCHARGE=1` |             +693 |            +763 |
| `HHKB_SCAN_USB_FAST=1`        |             +521 |            +523 |
| `HHKB_SCAN_ROW_ORDER=1`       |             −856 |            −327 |
| `HHKB_SCAN_MODE_SPLIT=1`      |              +55 |            +264 |
| `HHKB_SCAN_JIS_PACKED=1`      |             −655 |            −879 |
| `HHKB_SCAN_SLOT_PROFILE=1`    |           +1 161 |          +1 465 |
| `HHKB_SCAN_SLOT_PROFILE=2`    |           +1 328 |          +1 392 |
| Hybrid JIS defaults           |             −662 |            −386 |

#### USB Scan Timing by Model

Median of nine warm idle scans in the [scan_emu.py](../../tools/scan_emu.py) emulator with Arm GNU 15.3.Rel2 at 32 MHz (`HHKB_SCAN_DIAGNOSTICS=1`, VIA, PFU channel, WASD [SOCD](via.md#8-socd), [Rapid Trigger](via.md#4-rapid-trigger) on, [SOF Lock](#usb-sof-synchronization) enabled, runtime debug output off):

| Model                | Cycles | Time, µs | Raw scan ceiling, Hz |
| -------------------- | -----: | -------: | -------------------: |
| Classic ANSI         | 23 124 |   722.63 |                1 384 |
| Classic Type-S JIS   | 26 351 |   823.47 |                1 214 |
| Hybrid ANSI (Type-S) | 23 208 |   725.25 |                1 379 |
| Hybrid JIS (Type-S)  | 26 917 |   841.16 |                1 189 |

The ceiling in the table is the reciprocal of the raw scan time. Firmware schedules USB scans up to 1,000 Hz; on hardware measurements, **ANSI** stably reaches **1,000 Hz** while **JIS** reaches **997 Hz**. SOF Lock aligns the scan phase to USB frames outside the matrix-scan routine, which can affect real-world frame timing (not modeled by the emulator).

On USB power (and on all Classic models), the CPU runs at 32 MHz (`HSI16 * 4 / 2`) with the ADC clocked at `PCLK / 2` (16 MHz). On Hybrid battery power, the CPU drops to 4 MHz (`HSI16 / 4 * 4 / 4`) and the ADC switches to `PCLK / 4` (1 MHz).

Scan pulse timings are configured in [classic_matrix.c](../../modules/ec/classic_matrix.c) (and [matrix.c](../../modules/ec/matrix.c) for Hybrid):
- **Discharge pulse** (`PC8`, storage capacitor reset, placed before the row strobe): **2 µs** on USB (`adc_autoff == 0`) and **4 µs** in `adc_autoff` mode (battery).
- **Row charge pulse** (full duration from pulling the row low to releasing it): on USB, firmware waits at least **2 µs** (`row_settle_us`) for settling, then starts the ADC and holds the row active until the result is read — the full pulse is about **5 µs** (in the emulator on Hybrid JIS ≈ **4.97–5.28 µs**). On battery (4 MHz), the settle delay is **4 µs**.
- **Per-key data processing** (multiplexer switching, PCHIP travel calculation, Rapid Trigger / hysteresis, and matrix state update): about **5.0 µs** (~160 cycles) on USB at 32 MHz.
- **Total per key** (discharge + row charge pulse with ADC + data processing): **~12.0 µs** (~385 cycles) on ANSI (60 keys) and **~11.9–12.2 µs** (~382–390 cycles) on JIS (69 keys).

### Recovery, VIA, and USB

| Flag                                                                       | Purpose                                                                                                                        |
| -------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------ |
| `HHKB_SW6_REBOOT_TO_BANK1=1`                                               | With [`DIP 6`](backup-restore.md#dip-6) ON at boot, invalidates Bank 2 and enters the stock updater (`=0` disables)                                         |
| `HHKB_PFU_CHANNEL=1`                                                       | Default for all models: exposes the stock HID update interface (`=0` omits; endpoints `EPNUM_PFU_OUT=0x05`, `EPNUM_PFU_IN=0x84`)|
| `VIAL`, `VIA_V3`                                                           | Enabled in `config.h`                                                                                                          |
| `VIA_FULL_SETTINGS_RESET`                                                  | Enables full settings reset                                                                                                    |
| `HHKB_COMPACT_STORAGE`                                                     | Selects [compressed EEPROM storage](#compressed-eeprom-storage)                                                                                              |
| `DEBUG_CONSOLE_ENABLE`, `HHKB_USB_REPORT_DIAGNOSTICS`, `DMK_GRAVE_ESCAPE` | Presence-checked and enabled by keyboard modules                                                                               |
| `NO_GAMEPAD`, `NO_MIDI`, `NO_RGB`                                          | Omit their respective subsystems                                                                                               |

### Reducing Firmware Size

The STM32 application must fit in the 64 KiB Bank 2 flash region. Disabling individual features saves Flash:

| How to disable                                                 | Flash saved | Effect                                                 |
| -------------------------------------------------------------- | ----------: | ------------------------------------------------------ |
| Remove `HHKB_SCAN_DIAGNOSTICS` from `config.h` and build flags |     1,404 B | Removes `[SCAN]` and detailed scan timing metrics.     |
| Add `#define NO_MOUSE`                                         |     1,244 B | Disables mouse keycodes.                               |
| Add `#define NO_COMBOS`                                        |     1,028 B | Disables configurable key combos.                      |
| Add `#define NO_MACROS`                                        |       952 B | Disables macros.                                       |
| Pass `HHKB_SOF_LOCK=0`                                         |       904 B | Disables USB SOF scan synchronization.                 |
| Pass `HHKB_PFU_CHANNEL=0`                                      |       692 B | Removes stock update HID interface (update via `DIP 6`). |
| Remove `HHKB_USB_REPORT_DIAGNOSTICS` from `modules/ec/module.cmake` |  244 B | Removes USB report counters.                           |

### Internal and Test Builds

| Flag                                                                              | Purpose                                                                  |
| --------------------------------------------------------------------------------- | ------------------------------------------------------------------------ |
| `DMK_FREERTOS_MUTEXES`                                                            | Opts into FreeRTOS mutexes (auto-enabled by split, RGB, I²C, or SPI)     |
| `HHKB_EEPROM_WRITE`, `SLOT_ADDRESS`, `SOF_LOCK_HOST_TEST`                         | Host test overrides                                                      |
| `HHKB_EEPROM_BASE`, `HHKB_EEPROM_LOG`, `HHKB_STORAGE_LOCK`, `HHKB_STORAGE_UNLOCK` | Compressed storage overrides (`HHKB_EEPROM_BASE` defaults to `0x08080000`)|

## USB SOF Synchronization

USB Full-Speed hosts send a **Start of Frame (SOF)** packet every 1 ms (1,000 Hz). With `HHKB_SOF_LOCK=1` (enabled by default), DMK locks the matrix scan timer phase to these USB SOF frames using `HHKB_SOF_MARGIN_US` (default `150` µs) so each scan completes right before the next USB poll. This minimizes input latency and jitter.

SOF synchronization can also be toggled for the current session in [VIA/DIA → Debug](via.md#9-debug). See [Debug & Diagnostics](debug.md) for runtime SOF diagnostics.

## Flash and RAM Usage

The [HHKB linker layout](../../modules/stm32/stm32l072_bank2.ld) provides **65,536 bytes of Bank 2 Flash** (`0x08010000–0x0801FFFF`) and **20,480 bytes of SRAM** (measured at commit `e7cc24e1` with Arm GNU Toolchain 15.3.Rel2):

| Variant                        | Flash used / 65,536 B | Flash free | RAM used (`.data+.bss`) / 20,480 B | RAM free |
| ------------------------------ | --------------------: | ---------: | ---------------------------------: | -------: |
| ANSI: Classic / Classic Type-S |       53,012 (80.89%) |     12,524 |                    15,208 (74.26%) |    5,272 |
| JIS: Classic Type-S            |       52,976 (80.84%) |     12,560 |                    15,816 (77.23%) |    4,664 |
| ANSI: Hybrid / Type-S          |       64,920 (99.06%) |        616 |                    15,680 (76.56%) |    4,800 |
| JIS: Hybrid / Type-S           |       64,956 (99.12%) |        580 |                    16,296 (79.57%) |    4,184 |

Inspect sections after a build with `arm-none-eabi-size -A -d build/hhkb-pro-script/dmk_hhkb_pro_stm32l072`.

## Compressed EEPROM Storage

DMK uses one atomic snapshot for all 4 keymap layers, 8 combos, the macro buffer, calibration, travel curve, and VIA/DIA settings on Classic and Hybrid (ANSI/JIS).

Storage occupies **1,772 bytes** — two 880-byte slots (20-byte header + up to 860 bytes of compressed data) and a 12-byte ownership/reset header across five fragments outside PFU regions: `0x08080480–0x080804FF`, `0x08080524–0x080806FF`, `0x08080D00–0x08080FFF`, `0x08081370–0x080813FF`, and `0x08081700–0x080817FF`.

| Region                  | Size    | Stock (PFU: Classic ANSI, Hybrid ANSI/JIS) | DMK Status                                        |
| :---------------------- | :------ | :----------------------------------------- | :------------------------------------------------ |
| `0x08080000–0x080802FF` | 768 B   | Keymaps (6 × 128 B layers)                 | Used by stock                                     |
| `0x08080300–0x0808034F` | 80 B    | Factory identity (model, rev, SN)          | Used by stock                                     |
| `0x08080350–0x0808044F` | 256 B   | Update/keymap log                          | Used by stock                                     |
| `0x08080450–0x080804FF` | 176 B   | Empty (`0x00`)                             | **Free** (`0x0480–0x04FF` used by DMK, 128 B)     |
| `0x08080500–0x08080523` | 36 B    | System flags                               | Used by stock                                     |
| `0x08080524–0x080805FF` | 220 B   | Empty (`0x00`)                             | **Free** (used by DMK)                            |
| `0x08080600–0x08080FFF` | 2,560 B | Empty (`0x00`)                             | **Free** (`0x0600–0x06FF` and `0x0D00–0x0FFF` DMK)|
| `0x08081000–0x08081200` | 513 B   | Factory EC tables (`128 × uint16_t`)       | Used by stock                                     |
| `0x08081201–0x0808130F` | 271 B   | Empty (`0x00`)                             | **Free**                                          |
| `0x08081310–0x0808133F` | 48 B    | `0xAAAA` marker and BL/App versions        | Used by stock                                     |
| `0x08081340–0x080813FF` | 192 B   | Empty (`0x00`)                             | **Free** (`0x1370–0x13FF` used by DMK, 144 B)     |
| `0x08081400–0x080817FF` | 1,024 B | Empty (`0x00`)                             | **Free** (`0x1700–0x17FF` used by DMK, 256 B)     |

Legacy DMK1/DMK2 records are not migrated (clear via [**Debug → Erase DMK EEPROM and restart**](via.md#9-debug) or [`DIP 5+DIP 6`](backup-restore.md#dip-5--dip-6) before saving).
