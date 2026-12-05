**Language:** [English](config.md) | [Русский](../ru/config.md)

**Documentation:** [Install](install.md) • [Backup & restore](backup-restore.md) • [Build](build.md) • [Config](config.md) • [Models](models.md) • [VIA & Debug](via-debug.md)

# Configuration

## Build Definitions

Pass comma-separated definitions with `./build_all.sh -b hhkb_pro -d ...` or `cmake -DDEFINE=...`. For example, use `-d HHKB_HYBRID,HHKB_JIS,HHKB_SCAN_PHASE_PROFILE=1` for a Hybrid JIS timing build. See the [build commands](build.md) for complete examples.

### Model and layout

- `HHKB_CLASSIC` selects the wired Classic. When no model selector is supplied, the build uses Classic.
- `HHKB_CLASSIC_TYPE_S` selects the wired Classic Type-S and its update container.
- `HHKB_HYBRID` selects Hybrid or Hybrid Type-S and enables the stock Nordic SPI transport, Bluetooth profiles, and battery power management.
- `HHKB_JIS` selects the 69-key Japanese layout and matrix. Omit it for 60-key ANSI. Combine it with the appropriate model selector.
- `HHKB_TYPE_S` is an obsolete name. Use `HHKB_CLASSIC_TYPE_S`. `HHKB_STUDIO` is reserved and rejected by the build.

### Scan timing and diagnostics

#### Defaults

- `HHKB_SOF_LOCK=1` (default) synchronizes scanning to USB frames. Use `=0` to build without SOF synchronization.
- `HHKB_SOF_MARGIN_US=150` (default) sets the USB frame timing margin in microseconds.
- `HHKB_RT_REBUILD_KEYS_PER_SCAN=2` (default) limits how many Rapid Trigger threshold cache entries are rebuilt per scan after relevant settings change. Use `=0` to rebuild the entire cache in one scan.

Classic JIS and Hybrid JIS enable packed scanning. Hybrid JIS also enables row-order and USB fast flags. Pass `=0` to override an individual default. `HHKB_HYBRID,HHKB_JIS` selects the model, and `HHKB_PFU_CHANNEL=1` is already the Hybrid default.

- `HHKB_SCAN_JIS_PACKED=1` uses a packed row sequence and `-Os` for the JIS scanner. It takes precedence over `HHKB_SCAN_ROW_ORDER` and has no effect on ANSI.
- `HHKB_SCAN_ROW_ORDER=1` visits only populated JIS rows in their original order. It has no effect on ANSI.
- `HHKB_SCAN_USB_FAST=1` skips timer reads used only by AUTOFF when scanning with AUTOFF disabled. Split mode already includes this optimization.

#### Debug

- `HHKB_SCAN_DIAGNOSTICS` compiles scan timing counters and is defined by default in `config.h`. It is checked by presence, so `=0` also includes the counters. Diagnostic output is controlled separately in VIA/DIA. To omit these counters, remove the default definition from `config.h` and omit the build flag.
- `HHKB_SCAN_PHASE_PROFILE=1` enables per-phase timing at R2 C0. Combine it with scan diagnostics and turn on Polling Rate Diagnostics in VIA/DIA to emit `[SCAN_PHASE]`. It defaults to off.
- `HHKB_SCAN_SLOT_PROFILE=1` measures R2 → R3 in C0. Set `=2` to measure the last row of C0 → R0 of C1. For `[SLOT]` output, enable scan diagnostics and Polling Rate Diagnostics in VIA/DIA.

#### Other flags

- `HHKB_SCAN_MODE_SPLIT=1` (off by default) compiles separate acquisition loops for normal ADC operation and AUTOFF.
- `HHKB_SCAN_EARLY_DISCHARGE=1` (off by default) starts discharging the next USB scan position as soon as the current row is released, within the same column.
- `HHKB_SCAN_1KHZ` was removed. VIA/DIA selects the USB scan rate on timer-based builds.

#### Hybrid JIS cycle comparison

Estimated 32 MHz cycles per warm USB scan at idle, using Arm GNU 15.3.Rel2 and the median of nine scans. Each flag was measured individually against an unoptimized baseline with scan diagnostics on and PFU off. The final row compares the current defaults with all three optimization flags disabled and PFU on. Negative values mean fewer cycles.

| Build | Δ cycles, RT off | Δ cycles, RT on |
| --- | ---: | ---: |
| `HHKB_SCAN_EARLY_DISCHARGE=1` | +259 | +421 |
| `HHKB_SCAN_USB_FAST=1` | +164 | +160 |
| `HHKB_SCAN_ROW_ORDER=1` | −1 253 | −1 171 |
| `HHKB_SCAN_MODE_SPLIT=1` | +163 | +110 |
| `HHKB_SCAN_JIS_PACKED=1` | −930 | −1 282 |
| `HHKB_SCAN_SLOT_PROFILE=1` | +1 199 | +1 461 |
| `HHKB_SCAN_SLOT_PROFILE=2` | +1 478 | +1 750 |
| Hybrid JIS defaults | −805 | −1 173 |

Both the hardware capture and the cycle comparison used the build defaults `HHKB_SOF_LOCK=1`, `HHKB_SOF_MARGIN_US=150`, and `HHKB_RT_REBUILD_KEYS_PER_SCAN=2`. SOF Lock was disabled at runtime for the hardware capture. The emulator measures the scanner directly and excludes USB scheduling and threshold-cache rebuilds.

With PFU enabled, 19 of 24 combinations fit Bank 2. For the shortest idle scan with RT off, set `HHKB_SCAN_JIS_PACKED=0,HHKB_SCAN_USB_FAST=0` and keep `HHKB_SCAN_ROW_ORDER=1` (23,320 estimated cycles). With RT on, keep packed scanning and set `HHKB_SCAN_USB_FAST=0` (23,025 cycles at rest, 28,142 at high ADC input). Keep `HHKB_SCAN_MODE_SPLIT` and `HHKB_SCAN_EARLY_DISCHARGE` off for both profiles.

On Classic Type-S JIS, packed scanning saves 919 modeled cycles with RT off and 1,247 with RT on at idle, and saves 436 bytes of flash. Row order alone saves 1,331 cycles with RT off but costs 116 bytes of flash. With RT on, packed scanning is faster. On Classic and Hybrid ANSI, USB fast adds roughly 300 cycles with RT off and 411–458 with RT on. Measurements use the same warm USB scan model, with runtime diagnostic output off.

The [998 Hz Mode A capture](https://github.com/aroum/dmk/issues/38#issuecomment-7430914071) used commit `a86620e5`, Arm GNU 15.3.Rel2 and these build flags:

```text
HHKB_HYBRID,HHKB_JIS,HHKB_SCAN_DIAGNOSTICS=1,HHKB_PFU_CHANNEL=0,HHKB_SCAN_MODE_SPLIT=0
```

The USB target was 1000 Hz, Rapid Trigger and SOF Lock were off, and Polling Rate Diagnostics was on. The keyboard was idle. Median scan time was 891 µs.

#### USB scan timing by model

These Build Firmware configurations include VIA, the PFU channel, WASD SOCD, Rapid Trigger and SOF Lock. Rapid Trigger was on for the estimates below. All runtime debug output was disabled, including Polling Rate Diagnostics. The firmware still included `HHKB_SCAN_DIAGNOSTICS=1`. The emulator measures the median of nine warm idle scans with Arm GNU 15.3.Rel2 at 32 MHz.

| Model | Cycles | Time, µs | Raw scan ceiling, Hz |
| --- | ---: | ---: | ---: |
| Classic ANSI | 20 213 | 631.66 | 1 583 |
| Classic Type-S JIS | 22 966 | 717.67 | 1 393 |
| Hybrid ANSI | 20 255 | 632.95 | 1 580 |
| Hybrid JIS | 23 112 | 722.25 | 1 385 |

The raw ceiling is the reciprocal of scan time. The firmware schedules USB scans at up to 1,000 Hz. SOF Lock aligns the timer with USB frames outside raw matrix acquisition. It can affect the observed cadence and deadline misses. The emulated scan times exclude that scheduling work. Enable Rapid Trigger and SOCD as needed in VIA/DIA.

### Recovery and USB

- `HHKB_SW6_REBOOT_TO_BANK1=1` (default) uses SW6 at boot to invalidate the DMK image and enter the stock updater. Keep SW6 off for normal use. Set `=0` for stock-style power-saving control. See [Backup & restore](backup-restore.md).
- `HHKB_PFU_CHANNEL=1` (Hybrid default) exposes the stock vendor HID interface for firmware updates. Set `=0` to omit that interface. If assigning endpoints in a custom USB build, `EPNUM_PFU_OUT` and `EPNUM_PFU_IN` default to `0x05` and `0x84`.
- `VIAL` and `VIA_V3` are enabled in the keyboard configuration and provide runtime remapping and HHKB settings. `VIA_FULL_SETTINGS_RESET` enables the full settings reset, and `HHKB_COMPACT_STORAGE` selects compressed EEPROM storage.
- `DEBUG_CONSOLE_ENABLE` enables USB HID Console. `HHKB_USB_REPORT_DIAGNOSTICS` is set by the EC module and enables report counters. `HHKB_GRAVE_ESCAPE` is set by the Grave Escape module and adds its key handling. These are presence checks.
- `NO_GAMEPAD` and `NO_MIDI` are defined by the keyboard configuration and omit their respective features.

### Reducing Hybrid JIS firmware size

The Hybrid STM32 application must fit in the 64 KiB Bank 2 flash region. The table shows how much flash each change saved **individually** in a Hybrid JIS test build with WASD SOCD on Arm GNU 15.3.Rel2. The baseline image used 65,448 bytes with selective LTO for settings and storage code. Savings vary with the source revision and build settings.

| How to disable                                                                                   | Flash saved | Effect                                                                                                      |
| ------------------------------------------------------------------------------------------------ | ----------: | ----------------------------------------------------------------------------------------------------------- |
| Remove the `HHKB_SCAN_DIAGNOSTICS` definition from `config.h` and omit it from the build defines |     1,404 B | Removes `[SCAN]` and detailed scan timing metrics.                                                          |
| Add `#define NO_MOUSE` to `config.h`                                                             |     1,244 B | Disables mouse cursor, button, and scroll keycodes.                                                         |
| Add `#define NO_COMBOS` to `config.h`                                                            |     1,028 B | Disables configurable key combos.                                                                           |
| Add `#define NO_MACROS` to `config.h`                                                            |       952 B | Disables macros.                                                                                            |
| Pass `HHKB_SOF_LOCK=0`                                                                           |       904 B | Disables synchronization of scanning to USB SOF.                                                            |
| Pass `HHKB_PFU_CHANNEL=0`                                                                        |       692 B | Removes the stock update HID interface from the running firmware. Use the [Bank 1 update flow](install.md). |
| Remove the `HHKB_USB_REPORT_DIAGNOSTICS` definition from `modules/ec/module.cmake`               |       244 B | Removes detailed USB report counters.                                                                       |
| Turn off **SOCD** in VIA/DIA → **HHKB Settings → SOCD**                                          |         0 B | Disables WASD opposite-direction handling at runtime. There is currently no build flag to omit the module.  |

The tested build already omits gamepad, MIDI, and RGB through `NO_GAMEPAD`, `NO_MIDI`, and `NO_RGB`. In builds with LTO fully disabled, `NO_MOUSE` alone left 300 bytes of flash, `NO_COMBOS` left 92 bytes, and removing detailed scan diagnostics left 408 bytes. `NO_MACROS` alone still exceeded the flash budget by 8 bytes.

For comparison, revision `f4312f8f` before SOCD used 65,060 bytes on Hybrid JIS with the existing selective LTO and still exceeded the flash limit by 564 bytes with LTO fully disabled.

### Internal and test builds

- `DMK_FREERTOS_MUTEXES` opts into FreeRTOS mutex support for modules that need it. Builds with enabled split, RGB, I²C, or SPI drivers set it automatically.
- `HHKB_EEPROM_WRITE` substitutes the EEPROM writer in storage tests. `SLOT_ADDRESS` overrides the legacy slot base used by the migration reader and legacy-storage tests. `SOF_LOCK_HOST_TEST` is used by host-side SOF tests.
- `HHKB_EEPROM_BASE` overrides the compact storage base address (default `0x08080000`). `HHKB_EEPROM_LOG` overrides its logger. `HHKB_STORAGE_LOCK` and `HHKB_STORAGE_UNLOCK` override the storage critical section as a pair.

## Matrix Scanning

- **ANSI (60 keys):** 15 columns × 4 rows matrix (all positions populated).
- **JIS (69 keys):** 15 columns × 5 logical rows matrix (69 physical switches, active `populated` mask).

DMK selects the multiplexer column, pulses `PC8` to discharge measurement capacitor `C57`, pulls the target row active `LOW`, waits for analog settling, performs ADC conversion, restores the row to `HIGH`, and proceeds to the next key. `PC14` powers the analog matrix circuit, `PC7` enables the op-amp, and `PA1` serves as `ADC1_IN1`.

The timer-driven scanner is enabled by default. VIA/DIA selects 50, 125, 250, 500, or 1000 Hz. At 1000 Hz the nominal period is 1000 µs, with SOF synchronization adjusting scan phase relative to the USB frame. The scanner runs from SRAM, with TIM2 providing analog delays.

### USB SOF measurements on Classic ANSI

SOF synchronization is enabled by default through `HHKB_SOF_LOCK=1`. Use the session toggle in VIA/DIA under Debug for an A/B comparison. USB diagnostics, Polling Rate Diagnostics and the other VIA/DIA debug controls remain available. The implementation is described in [PR #10](https://github.com/aroum/dmk/pull/10).

On November 25, 2026, the user tested HHKB Classic ANSI on Linux/Chromium with debug firmware `6af27377` from [Actions #45550849676](https://github.com/aroum/dmk/actions/runs/45550849676). That firmware allowed switching SOF through VIA. The user waited 10 seconds before each recording, then pressed keys. Logs `hid-console-2026-11-25T06-49-12.743Z.txt` and `hid-console-2026-11-25T06-49-44.669Z.txt` correspond to SOF On and Off. The logs do not record the remaining settings or USB topology.

| HID Console metric             | SOF On                      | SOF Off       |
| ------------------------------ | --------------------------- | ------------- |
| Nonzero per-interval `age_avg` | 948–984 µs, usually 948–949 | 988–1217 µs   |
| Typical per-interval `age_max` | 950–952 µs                  | 2265–2347 µs  |
| Largest recorded `age_max`     | 2942 µs                     | 2906 µs       |
| Diagnostic phase error `err`   | −5…+3 µs                    | lock disabled |
| New drops/resynchronizations   | 0 / 0                       | 0 / 0         |

`age` starts at the timer compare associated with a scan that publishes key changes and ends at the keyboard USB report completion callback. Reading the diagnostics resets `age_avg` and `age_max` for the next interval. Zero values indicate no completed measurements in that interval. These values include scanning, processing and USB delivery up to the callback. Physical key movement to application latency requires a separate measurement. `err` estimates the controller's phase correction. The cumulative `drop=97` and `resync=1` values predate both recordings and do not increase during them; the queue stays at `q=0`.

SOF On stabilized typical `age` values, but one of 12 active intervals still contains a 2942 µs peak after the 10-second wait. The log does not establish its cause or the number of individual high-latency events.

### JIS timing headroom

JIS scans 69 populated positions instead of ANSI's 60, a 15% increase in measurements. The scanner skips six unpopulated positions in the 5×15 matrix. Processing time also depends on RT, curves, calibration and diagnostic streaming. An ANSI `age` near 949 µs does not specify the scan duration or establish JIS headroom.

At 1000 Hz the SOF controller estimates scan-and-publication time, adds `HHKB_SOF_MARGIN_US` (150 µs by default), and clamps the lead to 50–950 µs. Both logs show `lead=950`, the upper limit. Physical JIS validation must check `[SCAN] work_max`, `miss` and `q_full`. Preserving the full 150 µs margin at the maximum 950 µs lead requires work to fit within 800 µs. Increasing `miss` or work exceeding the 1000 µs period indicates insufficient time for the selected settings. These Classic ANSI measurements leave JIS operation at 1000 Hz unverified.

## Matrix and Peripheral Pinout

- **Matrix:** 4 rows × 15 columns (ANSI) or up to 5 rows × 15 columns (JIS).
- **Rows:** `PB0`, `PB1`, `PB2`, `PB10` (`GPIOB` masks `0x001`, `0x002`, `0x004`, `0x400`).
- **Columns:** Two 74HC4051 analog multiplexers. `PC6` selects U1 (columns 0–7), `PB15` selects U2 (columns 8–14); `PB12`, `PB13`, `PB14` drive channel addresses.
- **Analog frontend:** `PC14` sensor power, `PC7` op-amp enable, `PC8` C57 capacitor discharge, `PA1` ADC input (`ADC_IN1`).
- **DIP switches:** `PA3`–`PA7` and `PC4`, active low.
- **LEDs:** `PA8` and `PA9` (Classic and Hybrid). [VIA](https://www.usevia.app/) / [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html) assigns Off, Debug heartbeat, Caps Lock, Fn layer, or DF(2) independently; by default PA8 indicates Caps Lock, PA9 indicates Fn layer.

## Factory Data and Calibration

Factory classic-mode thresholds are read from the keyboard's EEPROM at startup. A single DMK build preserves individual thresholds when installed across different boards. User calibration stores each real key's baseline and peak in the [compressed EEPROM snapshots](via-debug.md#compressed-eeprom-storage), together with the keymap and VIA/DIA settings. Disabling user calibration selects default calibrated ranges without overwriting factory tables.

## DIP Switches

| Switch | What ON does at boot |
| ------ | -------------------- |
| SW1 | Enables Paranoid Mode. DMK exposes the main input HID interface and disables VIA/Vial, the debug console and the PFU update channel. |
| SW2–SW4 | No fixed actions in DMK. |
| SW5 | Clears recognized DMK EEPROM settings when SW6 is also ON. SW5 alone performs no erase. |
| SW6 | Invalidates Bank 2 and enters the PFU Bank 1 updater. With SW5 OFF, DMK settings are preserved. |

To select base/Fn layer pairs, use VIA/DIA `DF(0)` and `DF(2)` keycodes. Fn + Tab toggles Caps Lock. See [Backup and restore](backup-restore.md#sw6-recovery).

### Paranoid Mode

Paranoid Mode limits which USB interfaces DMK exposes to the host. Set **SW1 to ON** before powering on the keyboard. DMK reads SW1 once at boot.

The main HID interface still sends normal input, including keyboard and any media or mouse reports already supported by the build. DMK removes the VIA/Vial Raw HID interface, the debug console and its PFU update channel from the USB configuration and skips their background servicing. Your saved keymap and settings remain in use. While the mode is active, VIA, Vial and DIA cannot configure the keyboard over USB.

To restore configuration and update access, set **SW1 to OFF** and restart the keyboard. On a battery-powered Hybrid, unplug USB and also remove the batteries to ensure a full power cycle. The physical SW6 route to the stock Bank 1 updater remains available with SW5 OFF.

## Hybrid Only: Transport, Profiles, and Power

PC13 reads LOW on USB power and HIGH on battery. On battery, DMK sends 6-key HID reports over SPI to the stock nRF module and uses dedicated battery scan rates. On USB, reports default to USB. **BT / USB** switches to the last Bluetooth profile even with USB plugged in. Bluetooth report timing is controlled by the Nordic chip and is independent of matrix scanning.

Four Bluetooth profiles are supported. **BT Select 1–4** selects a bond; **BT Pair 1–4** starts pairing in a chosen slot. **BT Next** cycles through slots. The last selected slot is saved in EEPROM.

The factory nRF is SPI master on PA15/PB3–PB5 (Mode 3, 125 kHz). PB6 requests polling (Attention), PD2 controls module enable. STM32 application lives in Bank 2 starting at `0x08010000`.

The common [VIA controls](via-debug.md) also configure USB matrix rate, calibration, actuation and hysteresis, Rapid Trigger when compiled in, ADC oversampling, hold-tap timing, and the base modes of both LEDs. Hybrid-specific battery, profile, and PC5 controls are listed below. The Classic factory calibration table must not be assumed to match Hybrid hardware.

### Hybrid power-off behaviour

All Hybrid builds use the stock-style OFF implementation: Nordic idle over SPI, STM32 STOP without holding PD2 high, and resume without STM32 reset after ordinary OFF. No additional build flag is required. The earlier MIT/stock comparison builds have been removed from CI. Hybrid ANSI and JIS artifacts include the same implementation, including Type-S.

### Power modes and PC5

- **USB active:** USB output by default. Configured inactivity or BT Sleep can enter sleep. PC5/BT Power can enter USB soft-OFF: the USB device remains enumerated, while matrix scanning, sensor power and normal LEDs are disabled. STM32 keeps the scheduler, USB and SPI alive; the idle request is repeated about every 3 seconds without blocking PC5 polling. Unplugging USB while OFF enters battery STOP. Inserting USB into battery OFF still resets into the USB path.
- **Battery active:** Bluetooth output. Matrix scanning targets a fixed 11 ms period. Radio report timing is determined by the stock Nordic firmware. See the Bluetooth scan-rate section below.
- **Sleep:** BT Sleep, the configured PC5 action, or inactivity (default 30 min; 0 disables automatic sleep) enters Nordic-idle sleep on either power source. With automatic sleep enabled, a no-connection notification lasting 60 seconds also enters sleep. DMK releases keys and sends the disconnect/idle SPI exchange, repeating a consumed request at 200 ms intervals while disconnection is unconfirmed (up to six retries; total wait bounded to about 3 seconds), then blanks LEDs and stops regular matrix scans. VIA/DIA Wake with matrix enables 1–10 Hz probes (default 1 Hz); off enters ordinary OFF directly. PC5 release after 0.1–2 seconds, an enabled matrix probe, a power-source change or a new Nordic slot-connected notification wakes. Wake requests the last BT profile when Bluetooth output is selected. Holding PC5 2 seconds performs the configured long action without an intermediate wake. The power-off-after-sleep timer offers 0 (never), 1/3/5/10/20/30/40/50/60 min; default 3 min. It enters ordinary OFF only on battery; USB sleep does not automatically enter OFF.
- **Ordinary OFF:** request Nordic idle and wait for request consumption/disconnection, then battery STOP or USB soft-OFF without raising PD2. Hold PC5 at least about 1 second and release before 10 seconds to resume without STM32 reset; blue indicates readiness. Holding 10 seconds cancels wake: orange for about 3 seconds, wait for release, repeat the Nordic idle exchange and remain OFF. Critical-battery STOP is separate: PC5 is masked and USB wake resets STM32.

Short PC5 presses last 0–0.5 seconds and show the connected profile by default. VIA/DIA can assign no action, battery display, sleep, next profile, or last Bluetooth profile/USB toggle. Long presses fire after two seconds and default to OFF; VIA/DIA can assign sleep or pairing of the last profile. The guarded OFF wake gesture is fixed.

The SPI protocol and original STOP implementation retain their MIT attribution. The selected ordinary OFF path follows the supplied stock analysis; repeated power-button cycles, Bluetooth reconnection and direct sleep-to-OFF were confirmed by the tester. Wake with matrix affects key probing only, not PC5 behaviour.

### Differences from stock sleep and OFF

On battery, DMK aims to reproduce stock clocks, ADC operation, Nordic idle signalling, PC5 handling and STOP to obtain stock-level consumption. OFF reached 0.21 mA on the tested keyboard. Stock powers off directly; DMK adds optional sleep with matrix wake. With matrix wake disabled, a sleep request enters OFF immediately. With it enabled, sensors are powered only for probes at 1–10 Hz (default 1 Hz), until a key wakes the board or the configured battery sleep-to-OFF timer expires.

Additional VIA/DIA settings control inactivity, sleep-to-OFF timing, sleep scan rate, PC5 actions, battery oversampling and LEDs. The critical-battery USB-only wake path remains separate. PC5 handling does not depend on the matrix-wake checkbox. See the [current consumption comparison](../../README.md#hybrid--battery-power).

### Measured battery consumption and thresholds (Hybrid)

The current measurements are published in the README, separately for Classic and Hybrid. They were received on 21 November 2026 and apply to one keyboard; higher sleep probe rates still require hardware measurements.

On battery, Hybrid now uses the stock-style clock tree described by static firmware analysis: HSI16 /4 → PLL ×4 /4 → 4 MHz CPU/AHB/APB, voltage Range 1, and zero Flash wait states. ADC1_IN1 uses synchronous PCLK/4 = 1 MHz, 12-bit single software-triggered conversions, minimum 1.5-cycle sampling time, and **LowPowerAutoPowerOff** (automatic power-down after each conversion). The pre-conversion row settling delay is approximately 25 µs. Oversampling is off by default; the independent battery 4x toggle remains an optional departure from the stock settings.

Battery matrix scanning has a fixed **11 ms target period (about 90.9 Hz)**. Its VIA/DIA frequency dropdown and setter have been removed; previously stored battery rates are ignored. This is matrix timing, not the BLE connection interval or a guarantee of report delivery. The USB CPU/ADC clocks, scan-rate options and analog delays retain their existing DMK settings: 32 MHz CPU and 16 MHz ADC. On power-source changes, PLL, Flash latency, ADC mode, TIM2 and tickless SysTick parameters are restored for the selected path.

USB/TinyUSB, CRS, HSI48 and unused analog reference buffers are disabled on battery; cable detection is polled every 100 ms by the USB task. Unlike the analyzed stock busy loop, DMK retains tickless idle/WFI between scans. **LowPowerAutoPowerOff refers to the ADC**, independently of the keyboard inactivity timeout (30 minutes by default, configurable). VIA/DIA **Wake with matrix** enables sleep with 1–10 Hz probes (default 1 Hz); when off, sleep requests enter ordinary OFF directly. Both paths request Nordic idle. Sleep keeps the scheduler running between probes; battery OFF enters STOP. Both LEDs are blanked in sleep. Idle indicator checks use 250 ms, active status patterns 50 ms, sleep 1 second. Other interrupts/tasks can wake the CPU sooner.

Battery OFF disables the ADC regulator, TIM2, USB and HSI48, clears matrix/multiplexer outputs and enters STOP. USB soft-OFF keeps USB/CPU/SPI alive while TIM2 scanning and analog sensor outputs are disabled. SWD markers: `hhkb_stop_stage` 1 = preparation, 2 = waiting for button release, 3 = before WFI, 4 = returned from WFI, 5 = timing the button, 6 = resume. `hhkb_stop_wake_count` counts WFI returns. Both are volatile RAM diagnostics.

The [README](../../README.md#scan-rate-and-power) contains the current Classic and Hybrid consumption tables.

The battery display uses discrete hardware thresholds, not a continuous voltage-to-percentage conversion. During the reported supply-voltage sweep:

- **Above-low-battery band (displayed 100%, four orange flashes):** observed from 3.00 down to 2.25 V.
- **15%, three flashes:** observed from 2.24 down to 2.14 V.
- **5%, two flashes:** observed from 2.13 down to 2.03 V.
- **0%, one flash:** observed at 2.02 V; this does not mean immediate power loss.
- The keyboard was no longer operating at 1.71 V. The exact shutdown voltage was not established.

Thus the observed threshold transitions fall between 2.25–2.24 V, 2.14–2.13 V, and 2.03–2.02 V. These are sample measurements; tolerance and hysteresis were not characterized. Displayed 100% means none of the low-battery thresholds is active, not a fully charged battery. USB power does not charge the batteries.

### Hardware and license notes

The ANSI matrix and SPI protocol follow the supplied [l3tnun/hhkb_hybrid](https://github.com/l3tnun/hhkb_hybrid) research. Its `nrf_spi.c` and `power.c` have MIT headers; only protocol handling and the STOP wake sequence were adapted. See the attribution and full upstream notice in [LICENSE.protocol](../../modules/hybrid/LICENSE.protocol). Factory and patched PFU containers remain outside Git.

JIS coordinates and the Hybrid factory calibration map remain unverified. A successful build does not establish that the keyboard boots, pairs, wakes from STOP, or reaches the expected battery current on real hardware.

## Bluetooth scan rate and report delivery (Hybrid)

Matrix scan frequency is configured independently of Nordic report delivery. The separate radio chip controls Bluetooth timing. The tester reports a negotiated BLE connection interval of 15 ms (about 66.67 connection intervals/s) on their host. This is not a universal 50 Hz Bluetooth limit or a guarantee of one HID report per interval. The HID measurement script observed 21.9 reports/s during typing, including typing pauses and host scheduling; this does not measure the connection interval. An HCI trace is needed to verify connection parameters and changes. The supplied static analysis of Hybrid stock firmware finds an approximately 11 ms battery matrix period. Increasing matrix frequency cannot force the radio to send faster.

## Bluetooth HID report intervals on macOS (Hybrid)

Unplug the HHKB USB cable, connect it over Bluetooth, and run from the repository root:

```bash
uv run --with hidapi python3 keyboards/hhkb_pro/tools/measure_bt_hid.py --list
uv run --with hidapi python3 keyboards/hhkb_pro/tools/measure_bt_hid.py --device 0 --seconds 20
```

Replace 0 with the HHKB index. Press and release several keys during capture. If macOS blocks the input reports, grant the terminal Input Monitoring permission and restart it. The script keeps timestamps only. Typing cadence and host buffering affect the reported intervals, so use an HCI trace for the BLE connection interval.

### PacketLogger

Sign in to [Apple Developer Downloads](https://developer.apple.com/download/all/) and download **Additional Tools for Xcode**. Copy `PacketLogger.app` from the DMG's Hardware folder to Applications.

```bash
open -a PacketLogger
mdfind 'kMDItemFSName == "PacketLogger.app"'
```

If capture is unavailable, follow [Apple's Bluetooth logging profile instructions](https://developer.apple.com/bug-reporting/profiles-and-logs/) for macOS. Start capture before reconnecting the Hybrid and then press and release a few keys. Find **LE Connection Complete** or **LE Enhanced Connection Complete** and later **LE Connection Update Complete** events for the same handle. Multiply the raw interval by 1.25 ms. If the tool already displays milliseconds, use the displayed value.

DMK firmware for HHKB (Classic & Hybrid, ANSI & JIS) provides real-time diagnostic logging via standard USB HID Console interface. This enables tracking EC capacitive matrix state, measuring raw ADC values, monitoring matrix scan rates, and inspecting VIA/DIA configurator communication.

By default, all debug logging channels are **disabled** to avoid unnecessary MCU and USB bus overhead.

### Nordic shutdown exchange

The SPI protocol handling is adapted from the MIT reference with its attribution retained. Poll `0x02` receives `AA 40 00 00 00 00 00 00 00` plus the idle byte already on MISO. The matching Nordic follow-up `0x03` receives `AA 10 00` for idle. Control replies have priority over battery/keyboard reports; unsolicited follow-ups are ignored. Shutdown waits up to 100 ms for an existing control follow-up, then services SPI/watchdog for at least 1.5 seconds and up to roughly 3 seconds for request consumption, disconnection and SPI completion. It then enters STOP without holding PD2 high. Ordinary OFF resumes without STM32 reset; critical-battery STOP wakes only on USB and resets; ordinary OFF also resets on USB insertion. Nordic idle is not proof of Nordic System OFF.

PD2 is observed HIGH after GPIO initialization and LOW after peripheral setup in the supplied stock analysis, including reset-based boots. DMK experiments indicate that HIGH stops the stock Nordic, but the dump alone does not establish whether this pin controls reset or power. A Nordic restart after a pulse is an inference, not a verified pin function.

DMK reproduces this PD2 sequence for Hybrid: after the early SW6 check, Bank 2 enables the GPIOD clock, preloads HIGH and selects push-pull output without pull resistors. PD2 stays HIGH through platform and peripheral initialization, then goes LOW after the SPI slave and its IRQ are ready. Each matrix scan reasserts PC14 HIGH and PD2 LOW. Sleep and OFF do not raise PD2, and ordinary OFF resumes without a new startup pulse. Reset-based boots execute the startup sequence again. No fixed pulse duration is assumed; the HIGH interval follows initialization time and needs measurement on hardware. Classic builds do not execute this PD2 sequence; Bank 1 is not modified.

### Scan overruns

The HHKB scanner shares task priority with USB and key processing and yields after
each complete scan. A timer notification received during acquisition remains
pending for the next scan. This avoids waiting an additional full period after
a small overrun. With detailed diagnostics, `miss` counts notifications coalesced
beyond the one used to start a scan. Earlier builds also discarded notifications
at the end of acquisition, so their `miss` values are not directly comparable.
Acquisition time above 1000 µs still prevents a sustained 1000 Hz scan rate.
