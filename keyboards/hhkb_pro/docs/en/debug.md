**Language:** [English](debug.md) | [Русский](../ru/debug.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Debug & Diagnostics

**HHKB Settings → Debug** in **VIA / DIA** provides toggles for diagnostic logging channels and session-only USB SOF phase lock. All logging is disabled by default so it does not load the MCU or USB bus.

## Enabling HID Console in VIA / DIA

- In [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html), open the **Console** tab.
- In [VIA](https://www.usevia.app/):
  1. Click the gear icon (**Settings**).
  2. Enable **Show HID Console tab**.
  3. Switch to the **HID Console** tab in the top navigation bar.

> [!TIP]
> The buttons in the top-right corner of the **HID Console** tab in VIA let you save the log to a file or clear the output.

## Logging Channels and Output Format

- **Analog Matrix Diagnostics:** real-time stream of capacitive sensor samples `[ANALOG]` (sampled at most once every 20 ms / 50 Hz; every matrix scan still processes all populated keys).
  ```text
  [ANALOG] R<row> C<col> : raw=<raw> base=<base> peak=<peak> travel=<norm/10>% <DN|UP>
  ```
  - `R<row> C<col>` — row and column coordinates in the matrix.
  - `raw=<raw>` — current 12-bit ADC sample (`0–4095`).
  - `base=<base>` — resting sensor level (baseline) stored during calibration.
  - `peak=<peak>` — peak value at full key travel.
  - `travel=<norm/10>%` — computed key travel percentage (`0–100%`) along the PCHIP curve.
  - `DN` / `UP` — logical actuation state (`DN` = pressed, `UP` = released).
  - **Silence threshold filtering:** intermediate samples are emitted only when raw ADC changes by more than **±40 counts**, or immediately on `DN` $\leftrightarrow$ `UP` transitions.

- **Calibration Diagnostics:** real-time progress bar and calibration log:
  - Peak update: `[CAL] R%u C%u peak: %u -> %u`
  - Progress bar: `[CAL] [====================] 100% 60/60 R%u C%u peak=%u base=%u` (or `/69` for JIS).

- **Polling Rate Diagnostics:** periodic output of actual matrix scan rate and USB task loop frequency:
  ```text
  [RATE] matrix=1000 Hz, usb_loop=500 Hz
  ```
  - `matrix`: measured full-matrix scan rate. Selecting 1000 Hz sets a 1 ms target period; actual rate depends on scan duration and load.
  - `usb_loop`: USB task iteration frequency, not USB HID report rate. When idle, HHKB waits for notifications with a 1-second background check (shorter while an EEPROM write is pending). The input queue and USB events wake the task immediately. The HID endpoint declares `bInterval=1` (1 ms).

- **VIA Telemetry Diagnostics:** diagnostic output of incoming and outgoing VIA v3 protocol packets (`[VIA_DIAG] rx=... tx_sub=...`).
- **EEPROM Write Diagnostics:** telemetry for writing and verifying [compressed EEPROM snapshots](config.md#compressed-eeprom-storage).

## USB Report Diagnostics

Enable **Debug → USB Report Diagnostics** to print a `[USB]` line once per second while USB is active (saved with the other debug flags). Counters run from boot and wrap at `uint32`:

- `sub`: reports accepted by TinyUSB for transmission.
- `done`: HID IN completions reported by TinyUSB.
- `busy`: send rejected even though the endpoint looked ready; the report remains queued for retry (not a drop and not a USB NAK counter).
- `drop`: reports dropped after a bounded number of queue retries while USB is active.
- `resync`: state recoveries after draining a full queue.
- `q`: current report queue depth at the time of measurement.

`sub` and `done` can differ while a transfer is in flight or after unplug. HID Console output itself affects timing; compare runs with identical logging settings.

### Session USB SOF Synchronization

USB SOF synchronization is enabled by default via [`HHKB_SOF_LOCK=1`](config.md#usb-sof-synchronization). The toggle in **Debug** lasts until reboot. The EC console prints the latest change once USB is ready.

For comparisons, use a diagnostic build with **Debug → Polling Rate Diagnostics**:
- `[SCAN] actual`: actual matrix frequency; `work_max`: maximum scan + publish duration (µs); `miss`: missed deadlines; `q_full`: failed queue sends.
- `[LAT] lock=0`: synchronization disabled or not locked; age/error estimates require USB trace verification.
- `[VIA_DIAG] tx_fail`: applies to VIA/DIA responses, not keyboard reports.

In A/B tests, keep console settings identical and skip the initial lock-in interval.

### Detailed Scan Timing (1000 Hz, ANSI and JIS)

In **Actions → Build Firmware → Run workflow**, enable **hhkb_scan_diagnostics**. This builds Classic ANSI (`classic`) with `HHKB_SCAN_DIAGNOSTICS=1` (Hybrid builds are skipped in this mode; `HHKB_SCAN_DIAGNOSTICS=1` is already enabled by default in `config.h`); the artifact name ends with `scan-debug` and contains a ready HFB container.

For a local Hybrid JIS timing probe, build with:

```bash
./build_all.sh -b hhkb_pro --mcu stm32l072 -d HHKB_HYBRID,HHKB_JIS,HHKB_SCAN_DIAGNOSTICS=1,HHKB_SCAN_PHASE_PROFILE=1 -c
```

With Polling Rate Diagnostics enabled, `[SCAN_PHASE]` reports the latest USB sample at `R2 C0` (`R1 C0` is unpopulated on JIS). Divide `process_ticks` and `adc_ticks` by `ticks_per_us` to convert to microseconds (subtract 2 µs discharge from `process_ticks` to estimate margin).

For offline build comparison, use the emulator (MIT license: `keyboards/hhkb_pro/tools/LICENSE.scan_emu`; requires `arm-none-eabi-nm` in `PATH`):

```bash
uv run --with unicorn --with pyelftools keyboards/hhkb_pro/tools/scan_emu.py time build/hhkb-pro-script/dmk_hhkb_pro_stm32l072
```

#### Scan Overruns

The HHKB scanner runs at the same priority as USB and key processing, yielding after each full scan. A timer tick arriving during a scan is preserved for the next scan. In detailed diagnostics, `miss` counts extra notifications coalesced at scan start. Scans longer than 1000 µs cap throughput below 1000 Hz.

## Bluetooth HID Intervals (Hybrid)

Matrix scan rate is independent of Nordic report transmission. `measure_bt_hid.py` works via `hidapi` on macOS, Linux, and Windows. Unplug USB, connect over Bluetooth, and run:

```bash
uv run --with hidapi python3 keyboards/hhkb_pro/tools/measure_bt_hid.py --list
uv run --with hidapi python3 keyboards/hhkb_pro/tools/measure_bt_hid.py --device 0 --seconds 20
```

On macOS, grant Input Monitoring permission to your terminal if prompted. For BLE connection interval analysis on macOS, capture an HCI trace with `PacketLogger.app` from **Additional Tools for Xcode** + the [macOS Bluetooth profile](https://developer.apple.com/bug-reporting/profiles-and-logs/) (look for **LE Connection Complete** / **LE Connection Update Complete** and multiply HCI units by 1.25 ms).
