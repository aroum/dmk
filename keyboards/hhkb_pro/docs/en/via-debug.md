**Language:** [English](via-debug.md) | [Русский](../ru/via-debug.md)

### Hybrid battery and Bluetooth LEDs

In the **LED** menu, enable **Show battery level on orange LED**, then in **Power** click **Show battery now** or assign **BT Battery** to a key. One, two, three, or four flashes indicate 0%, 5%, 15%, or above 15%, respectively. The 100% value means all three factory low-battery thresholds are inactive; it is not a precise charge measurement. Separate toggles in **LED** enable an orange low-battery warning (one flash every 30 seconds at 15%; two every 15 seconds at 5% or 0%), blue blinking while pairing (2 Hz pending, 4 Hz advertising), and 1–4 blue flashes when a profile is selected or connected. These settings are saved in EEPROM.

**PC5 short press** (0–0.5 seconds) can show the connected profile (default), show battery level, sleep, select the next Bluetooth profile, or switch the last Bluetooth profile/USB. **PC5 long press** (2 seconds) can turn power off (default), sleep, or pair the last profile. With matrix wake disabled, sleep requests enter OFF directly. With it enabled, sleep requests Nordic idle and probes the matrix at 1–10 Hz; PC5 release after 0.1–2 seconds wakes, or a 2-second hold performs the configured long action directly. The Power off after sleep timer enters ordinary OFF: Nordic idle handshake, then STM32 STOP without holding PD2 high. PC5 hold of at least about 1 second followed by release resumes without STM32 reset; a 10-second hold cancels wake. USB insertion wakes ordinary OFF by reset. Only critical-battery STOP masks PC5 and requires USB to wake by reset. These two STOP paths must not be confused. When USB is absent, selecting USB is deferred until cable connection.

### Travel curve

The ADC dropdowns use 1% steps: 2–94% at 1 mm, 4–96% at 2 mm, and 6–98% at 3 mm. To preview the actual lookup table and check the limits, run from the repository root:

```bash
uv run tools/ec_curve_visualizer.py
```

In **Calibration**, enable **Use travel curve** and enter the normalized ADC percentages measured at 1, 2 and 3 mm after calibrating the endpoints. The three points and both endpoints must be separated by at least 2 percentage points. Set maximum travel from 3.1 to 4.5 mm in 0.1 mm steps. Smoothing ranges from 0.0 (straight segments) to 1.0 (monotonic PCHIP) in steps of 0.1. A rejected curve falls back to the standard response. Refresh the menu to read **Curve status** after applying changes.

The active curve applies to actuation, classic hysteresis and Rapid Trigger. Requests above maximum travel are limited at runtime. With the curve disabled the standard 4.0 mm scale applies. Firmware saves the six parameters and regenerates the lookup table in RAM.

**Documentation:** [Install](install.md) • [Backup & restore](backup-restore.md) • [Build](build.md) • [Config](config.md) • [Models](models.md) • [VIA & Debug](via-debug.md)

# VIA/DIA & Debug

## Load the custom definition

In [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html), choose **Design → Load JSON**, select the HHKB `via.json`, and use **Connect keyboard**. Open **Console** to view diagnostic messages.

1. Open the [VIA web application](https://www.usevia.app/).
2. Open **Settings** and enable **Show Design tab**.
3. Open the new **Design** tab, choose **Load Draft Definition**, and select `via.json` from the keyboard directory or release assets.
4. Connect the keyboard and open **HHKB Settings**.

All variants appear as **HHKB Professional** (`cafe:4014`). The firmware reports the physical ANSI or JIS layout to VIA/DIA and Vial. After updating from an older build, load the shared `via.json` and authorize the new USB identity.

> [!TIP]
> **Blank keycaps (missing legends) on Layer 0:**
> If the keys on Layer 0 appear blank upon connecting to VIA, this is an asynchronous WebHID rendering race in the VIA web client. Simply click **Layer 1** and then return to **Layer 0** (`Layer 1 → Layer 0`) to immediately render all key legends from the cache.

## Check USB detection in Chrome

Use a USB data cable for this check, even on Hybrid. These pages inspect USB enumeration; a Bluetooth connection alone will not show the DMK USB identity. Type each address directly into Chrome's address bar:

1. Open `chrome://device-log`, then unplug and reconnect the keyboard. Look for the new USB/HID connection and any associated errors. If investigating a VIA connection failure, leave this page open while retrying **Authorize device** in the [VIA web app](https://www.usevia.app/).
2. Open `chrome://usb-internals` and find the keyboard among the connected USB devices. Inspect its product name, Vendor ID and Product ID. Refresh the device list or reopen the page after reconnecting if necessary.

For release **2026.11.22**, all supported DMK HHKB variants identify as **HHKB Professional**, VID `0xCAFE`, PID `0x4014` (`CAFE:4014`; case is irrelevant). Seeing this identity confirms that DMK has enumerated over USB, but does not by itself prove that typing or VIA/DIA communication works.

The **HHKB Keymap Tool does not recognize running DMK** because DMK uses different USB identifiers. This is expected. The factory firmware or Bank 1 recovery interface uses VID `0x04FE`; its PID and product name depend on the model and mode. Seeing `04FE` alone does not distinguish stock operation from recovery. Follow the [installation and SW6 recovery instructions](install.md) when returning to Bank 1 for an update.

If the keyboard is missing from Chrome's list, also inspect USB devices with your operating system's tools: **System Information → USB** on macOS, **Device Manager → device Properties → Details → Hardware IDs** on Windows, or `lsusb` on Linux. Try a known USB data cable and another port before assuming the firmware failed to install. If the OS sees DMK but VIA/DIA cannot connect, check browser authorization and, on Linux, the hidraw permissions described below.

For a support report, include your operating system, keyboard model, firmware version if available, the displayed product name and VID/PID, and relevant USB/HID log entries. State whether the device appears after reconnecting and whether typing works.

## Chromium on Linux sees the HHKB, but VIA/DIA cannot connect

If VIA/DIA detects **HHKB Professional** with VID/PID `cafe:4014` but reports that the keyboard is not responding, try granting Chromium access to its `/dev/hidraw*` devices. This rule grants the active local session user access to devices with this VID/PID.

```bash
sudo tee /etc/udev/rules.d/70-hhkb-via.rules >/dev/null <<'EOF'
SUBSYSTEM=="hidraw", KERNEL=="hidraw*", ATTRS{idVendor}=="cafe", ATTRS{idProduct}=="4014", TAG+="uaccess"
EOF
sudo udevadm control --reload-rules
```

Unplug and reconnect the keyboard's USB cable, reload VIA, and select the HHKB through **Authorize device**. Use the same `via.json`.

If the error persists, open `chrome://device-log`, try connecting through VIA/DIA again, and check for entries containing `HID` or `hidraw`.

## VIA/DIA vs Vial

Vial uses `vial.json` and supports runtime keymap editing. It does not support custom UI controls, so it cannot configure the actuation point, calibration, scan rate, LEDs, or Rapid Trigger. Use [VIA](https://www.usevia.app/) / [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html) for these settings.

## Select a system

Assign **DF(0)** or **DF(2)** from VIA/Vial Layers (Any: `0x5240` / `0x5242`). DF selects a session-only default layer; held MO/HT/One-Shot layers and toggled overlays retain priority. TO selects one overlay and clears other latched overlays, preserving held owners. Transparent keys fall back to DF. Both support layers 0–15; unsupported 16–31 and TT are rejected. System 1/2 actions are removed; replace old assignments. The former System 2 LED mode now indicates DF(2). Selections are not saved across restart. Bluetooth custom keycode IDs retain their positions through two unused reserved slots. Adapted from the TO/DF proposal by [bf39l, PR #26](https://github.com/aroum/dmk/pull/26) under the repository MIT license; TT was not imported.

## HHKB Settings Menu Reference

The custom settings interface in `via.json` consists of 9 submenus (`Scan Rate`, `Behavior`, `Calibration`, `Rapid Trigger`, `LED`, `Power`, `Bluetooth`, `SOCD`, `Debug`):

### 1. Scan Rate

- **Target scan rate:** Matrix polling frequency — 50, 125, 250, 500, or 1000 Hz when operating over USB.
  > [!NOTE]
  > **Bluetooth Polling Rate Limitation (Hybrid):** Over Bluetooth LE, HID report throughput is bounded by the negotiated Connection Interval (typically ~50 Hz / 20 ms). Adjusting Target scan rate in VIA/DIA is intended for USB operation and should be locked out in firmware while connected over Bluetooth.
- **ADC oversampling (4x):** Hardware ADC 4x averaging toggle. Active at 50–500 Hz; automatically bypassed (1x) at 1000 Hz. Saved in EEPROM and automatically restored when the rate drops back to 500 Hz or lower.
- **Battery ADC oversampling 4x (Hybrid):** Independent 4x averaging toggle for battery-powered operation.

### 2. Behavior

- **Tap-Hold:**
  - **Tapping term:** Hold-Tap and Layer-Tap timeout — 50 to 500 ms in 10 ms increments (default 220 ms).
  - **Permissive hold:** Instant hold resolution when a second key is tapped and released within the tapping term.
  - **Tap preferred:** Favors the tap action over the modifier/layer when rolling keys during fast typing.
  - **Quick tap:** Quick double-tap hold interval (0–500 ms in 10 ms steps; 0 disables, default 150 ms).
- **Grave Escape:**
  - **Ignore modifier in reports:** Suppresses `None`, `Alt`, `Ctrl`, or `GUI` in the outgoing report for Grave Escape.
  - **Always Escape with Alt / Ctrl / GUI / Shift:** Four per-modifier toggles.

### 2. Calibration and 5-Point PCHIP Travel Curve

Topre electro-capacitive switches exhibit a non-linear capacitance response curve: capacitance grows slowly during initial elastomer dome compression, then rises steeply once the dome collapses (tactile bump) around 2 mm. To accurately convert raw ADC values into linear physical travel distances, DMK implements a **5-point monotonic piecewise cubic Hermite interpolating polynomial (PCHIP)** with adjustable smoothing:

- **5 Anchor Points:**
  1. $0.0\text{ mm}$ $\rightarrow$ $0\%$ ADC signal (released key at rest, baseline).
  2. $1.0\text{ mm}$ $\rightarrow$ **ADC at 1 mm (%)** point (range 2–94%).
  3. $2.0\text{ mm}$ $\rightarrow$ **ADC at 2 mm (%)** point (range 4–96%).
  4. $3.0\text{ mm}$ $\rightarrow$ **ADC at 3 mm (%)** point (range 6–98%).
  5. **Maximum travel** $\rightarrow$ $100\%$ ADC signal (fully bottomed-out key, peak, range 3.1–4.5 mm).
- **Mathematics & PCHIP Algorithm:**
  - Slopes are computed between neighboring points while strictly preserving monotonicity: the generated curve is guaranteed never to overshoot or oscillate, and will never decrease during downward key travel.
  - **Smoothing** parameter (range $0.0$ to $1.0$): controls transition curvature. At $0.0$, the response is piecewise linear; at $1.0$, it is a smooth monotonic PCHIP curve.
  - **Steepness Guard:** The algorithm checks the maximum derivative. If slope exceeds 4x gain (more than 32 travel units per ADC quant), the curve is safely rejected with status `Curve too steep (max 4x)` and firmware falls back to standard linear travel response.
  - **Actuation Point vs. Maximum Travel Guard:** Firmware enforces an absolute safety clamp in runtime scanning: if the configured actuation point or Rapid Trigger press/release threshold exceeds the maximum travel depth (`max_travel = curve[125]`), firmware clamps it to `max_travel`:
    ```c
    uint16_t max_travel = curve ? curve[125] : 1000;
    if (scan_cfg.act_pm > max_travel) scan_cfg.act_pm = max_travel;
    ```
    This guarantees that key actuation can never be configured beyond the physically possible travel depth of the switch.

To preview and interactively tune the 5-point curve from the repository root, run the visualizer via `uv`:

```bash
uv run tools/ec_curve_visualizer.py
```

**Calibration Submenu Controls:**

- **Use travel curve:** Enables the non-linear 5-point PCHIP curve.
- **ADC at 1 mm (%), ADC at 2 mm (%), ADC at 3 mm (%):** Normalized intermediate anchor points. Points must have at least 2% spacing.
- **Maximum travel:** Physical switch bottom-out depth (3.1–4.5 mm in 0.1 mm increments).
- **Smoothing:** Curve smoothing factor (0.0 to 1.0).
- **Curve status:** RAM lookup table status (`Active`, `Disabled`, `Points need 2% spacing`, `Curve too steep (max 4x)`).
- **Use custom calibration:** Selects between PFU factory calibration constants and user calibration.
- **Start calibration:** Begins baseline capacitance capture (16 matrix scan cycles).

From **Start calibration** until **Finish and save**, physical keys remain visible in **Key Tester → Test Matrix**, but their presses are not sent as typing or keymap actions to USB or Bluetooth. Release all keys before starting and before finishing. Normal input resumes after Finish and save.

- **Print status to HID Console:** Dumps active calibration progress and peak metrics to the HID console.
- **Finish and save:** Validates and commits calibration to EEPROM.

Outside an explicit calibration session, baseline and peak remain fixed: runtime ADC spikes do not expand the saved range. Recalibrate after changing domes, silencing rings or key travel.

- **Actuation point:** Actuation depth (0.1–4.5 mm in 0.1 mm steps).
- **Release hysteresis:** Classic mode release buffer (0.1–4.5 mm in 0.1 mm steps; hidden when Rapid Trigger is enabled).
- **Rapid Trigger safety clamp:** Before a custom calibration is saved, effective RT press/release sensitivity is clamped to at least 0.4 mm (100 ‰) to prevent resting-noise oscillation.
- _(Note: firmware also tracks `Calibration status` and `Settings EEPROM` internally, though those read-only status rows are not exposed in the current `via.json`.)_

### 3. Rapid Trigger

- **Rapid Trigger:** Toggles continuous dynamic keystroke tracking without requiring keys to return to the top.
- **RT press sensitivity:** Travel distance downward to re-actuate after release (0.1–4.5 mm in 0.1 mm steps).
- **RT release sensitivity:** Travel distance upward from lowest point to de-actuate (0.1–4.5 mm in 0.1 mm steps).
- **Top dead zone:** Upper dead zone (0.0–0.6 mm in 0.1 mm steps) where returning resets keystroke and disarms RT.
- **Bottom dead zone:** Lower dead zone (0.0–1.0 mm in 0.1 mm steps, default 0.5 mm) where relaxing pressure near bottom-out keeps the key held.

### 4. LED Indicators

- **Blue LED (PA8):** Sets behavior for the blue LED:
  - `0`: Off
  - `1`: Debug heartbeat (1 Hz blink)
  - `2`: Caps Lock indicator
  - `3`: Fn layer activity indicator
  - `4`: Default layer 2 (`DF(2)`) indicator
- **Orange LED (PA9):** Identical 5 modes for the orange LED.

### 5. Power

- **Power Saving Mode:** Deep power-saving toggle when no USB host is present (charger-only, unmounted, or suspended):
  - When disconnected from USB host, turns off all LEDs and completely cuts power to the Topre capacitive sensor board (`PC14` and `PC7` pulled LOW) while suspending matrix scanning.
  - When a USB host connects, sensor power is restored and normal scanning resumes automatically.

### WASD SOCD

Open **HHKB Settings → SOCD** in VIA or DIA. SOCD is off by default, and all four keys behave as usual. When enabled, the firmware resolves **A/D** and **W/S** independently using keycodes from the active keymap.

| Mode                    | When both directions on one axis are held       |
| ----------------------- | ----------------------------------------------- |
| **Last Input Priority** | The most recently pressed direction is active.  |
| **Absolute Priority**   | The selected direction for that axis is active. |
| **Neutral**             | Both directions are released.                   |

When only one key in a pair remains held, it becomes active again. **Switch delay** ranges from **0 to 31 ms** in 1 ms steps. At 0 ms, the switch is immediate. A positive setting releases the old direction immediately and waits before activating the new one. The first isolated press is immediate. Releasing a pending direction cancels its press.

> **Warning.** Some games and tournaments prohibit hardware-assisted directional input. Using SOCD can lead to removal from a match or an account ban. The effect of the delay on the risk of penalties is unknown. [Valve's input automation policy for official CS2 servers](https://store.steampowered.com/news/app/730/view/6500469346429600836)

### 6. Debug

- **Firmware Version:** Displays the compiled DMK firmware version. Release 2026.11.22 reports `2026.11.22` here; HFB versions such as A4.50 are separate.
- **Analog Matrix Diagnostics:** Streams real-time `[ANALOG]` capacitance readings to the HID Console.
- **VIA Telemetry Diagnostics:** Diagnostic logging of incoming/outgoing VIA v3 packets.
- **Polling Rate Diagnostics:** Telemetry for matrix scan and USB report frequency.
- **Calibration Diagnostics:** Live tracking of sensor baseline values and capacitance drift.
- **Reset and recovery:** two independent buttons: erase DMK EEPROM and restart DMK, or return to Bank 1 while preserving DMK settings.

### Small readings near the released position

A reading around **5% travel when lightly resting a finger on a key or wiggling its keycap is normal** and does not, by itself, indicate a calibration problem. EC sensors detect small movements before the key reaches its actuation point; `UP` means the key is not logically pressed. The EC stream normally reports movement from about 5% travel, so the first visible value is not necessarily the resting value.

Check with both hands completely removed from the keyboard. If the readings stop, as in the reported test, this behavior is expected; silence does not prove an exact 0% reading. Persistent elevated readings with untouched keys, unintended presses, or changing calibration values after a restart need separate investigation. Keep every key fully released while capturing the baseline.

### Key Calibration Process

1. Toggle on **Use custom calibration** and ensure all keys are released.
2. Click **Start calibration** to record baseline resting capacitance levels. The baseline capture takes exactly **16 consecutive matrix scan cycles** (taking about 32 ms because calibration is capped at 500 Hz for a 1000 Hz target; with 4x oversampling enabled, each sample hardware-averages 4 ADC conversions). The accumulated sums are divided by 16 and saved as the zero-travel reference for each individual switch.
3. Fully press all keys you want to calibrate to record peak travel.
4. Click **Finish and save** to write calibration to EEPROM (only positions with valid travel range are updated).

> [!TIP]
> **Visual Tracking via Key Tester (Test Matrix):**
> Switching between VIA/DIA tabs **does not reset** active calibration — the state remains held in MCU RAM until _Finish and save_ is clicked.
> After clicking **Start calibration**, you can navigate directly to the **Key Tester** tab in VIA/DIA's top navigation bar and toggle on **Test Matrix**. In this mode, the visual layout lights up every physically actuated switch, giving you an immediate visual confirmation of which keys have already been bottomed out and which ones remain.
> Once all keys are pressed, return to **Configure** → **HHKB Settings** → **Calibration** and click **Finish and save**.

> [!NOTE]
> **Status Label Updates in VIA (Curve status, Calibration status, Settings EEPROM):**
> Dynamic status labels (such as `Curve status`, `Calibration status`, `Settings EEPROM`, and similar fields) do not continuously poll or update live in the VIA web interface. Due to the architecture of WebHID and the VIA web app, updated values for these labels are retrieved from the controller only when switching between submenus or reloading the page in the browser (F5 / Ctrl+R / Cmd+R). If you adjust curve parameters or perform key calibration, reload the VIA page or switch menus to read the updated status.
>
> For continuous live tracking of calibration progress and sensor activity, toggle on **Calibration Diagnostics** under _HHKB Settings_ → _Debug_ and open the **HID Console** tab (enabled in VIA settings via _Show HID Console tab_) to observe the textual progress bar and per-key travel peak updates.

## Debugging and HID Console

The **HHKB Settings** → **Debug** submenu provides granular toggles for diagnostic logging channels. By default, all diagnostic output is disabled to prevent unnecessary MCU and USB bus traffic.

### 1. Enabling the HID Console Tab in VIA

1. Open VIA settings by clicking the top gear icon (**Settings**).
2. Enable **Show HID Console tab**.
3. A new **HID Console** tab will appear in the top navigation bar.

### 2. Logging Channels and Output Formats

- **Analog Matrix Diagnostics:** Real-time stream of capacitive sensor samples `[ANALOG]`.
  - **Message Format:**
    ```text
    [ANALOG] R<row> C<col> : raw=<raw> base=<base> peak=<peak> travel=<norm/10>% <DN|UP>
    ```
  - **Field Explanations:**
    - `R<row> C<col>` — Matrix coordinates of the switch row and column.
    - `raw=<raw>` — Current 12-bit raw ADC reading (0–4095).
    - `base=<base>` — Resting capacitance baseline captured during calibration.
    - `peak=<peak>` — Peak capacitance reading at full bottom-out.
    - `travel=<norm/10>%` — Computed physical key travel percentage (0–100%) normalized against the PCHIP curve.
    - `DN` / `UP` — Binary actuation state (`DN` = pressed, `UP` = released).
  - **Quiet Threshold Filtering:** To avoid flooding the console and USB buffers, intermediate travel updates are sent only when the raw ADC signal changes by more than **±40 units**, or instantly upon any transition (`DN` $\leftrightarrow$ `UP`).

- **Calibration Diagnostics:** Live step-by-step progress logging for key calibration. Outputs baseline capture completion, real-time peak updates per key (`[CAL] R%u C%u peak: %u -> %u`), a visual progress bar `[CAL] [====================] 100% 60/60 R%u C%u peak=%u base=%u`, and ready-to-save notification.

- **Polling Rate Diagnostics:** Periodic telemetry logging actual matrix scan and USB loop frequencies (e.g. `[RATE] matrix=1000 Hz, usb_loop=500 Hz`).
  > [!NOTE]
  > **Matrix Scan Rate (`matrix`) vs USB Task Loop (`usb_loop`):**
  >
  > - `matrix`: Measured full-matrix scan rate. Selecting 1000 Hz requests a 1 ms period; actual throughput depends on scan duration and load. Use detailed scan diagnostics to verify deadlines.
  > - `usb_loop`: USB service-task iterations, not the USB HID polling rate. An idle HHKB waits for notifications with a one-second heartbeat; pending EEPROM work uses shorter waits. Input queues and USB events wake the task immediately. The HID endpoint still advertises a 1 ms interval (`bInterval=1`).

- **VIA Telemetry Diagnostics:** Diagnostic logging of incoming and outgoing VIA v3 protocol packets (`[VIA_DIAG] rx=... tx_sub=...`).
- **EEPROM Write Diagnostics:** Logs compressed EEPROM snapshot writes and verification details.

### Detailed scan timing (ANSI and JIS)

In **Actions → Build Firmware → Run workflow**, enable **hhkb_scan_diagnostics**. This builds the Classic ANSI (`classic`) variant with `HHKB_SCAN_DIAGNOSTICS=1` (Hybrid builds are skipped in that mode; note that `HHKB_SCAN_DIAGNOSTICS=1` is already enabled by default in `config.h`); artifact names end in `scan-debug` and contain the ready HFB container. To start logging, enable the corresponding diagnostic channel in VIA/DIA.

For a local Hybrid JIS timing probe, build with `./build_all.sh -b hhkb_pro --mcu stm32l072 -d HHKB_HYBRID,HHKB_JIS,HHKB_SCAN_DIAGNOSTICS=1,HHKB_SCAN_PHASE_PROFILE=1 -c`. With Polling Rate Diagnostics enabled, `[SCAN_PHASE]` reports the latest USB sample at R2 C0 (R1 C0 is unpopulated on JIS). The phase sample is snapshotted with the scan diagnostics and printed after the console queue drains, so both lines fit without enlarging the buffer. Divide `process_ticks` and `adc_ticks` by `ticks_per_us` to get microseconds. The former includes elapsed time since discharge began, before the deliberate wait. Subtract the 2 µs discharge budget to estimate any overrun. The latter covers the ADC start write through the completed read. The probe adds timer reads and samples one position, so compare overall throughput using regular builds.

After flashing, enable HID Console and **Debug → Polling Rate Diagnostics** in VIA/DIA. At 1000 Hz, watch `[SCAN]`:

- `raw` / `max`: current and maximum duration of acquisition plus key processing.
- `work_max`: maximum complete scan-and-publication duration, in microseconds. It should remain below 1000 µs with headroom.
- `miss`: timer deadlines missed since the previous diagnostic report; it should remain zero in steady operation.
- `q_full`: failed matrix-event queue submissions.

Compare ANSI/JIS at the same settings: RT off/on, curve off/on, simultaneous key presses, and Analog Matrix Diagnostics off/on. First calibrate, finish calibration, then leave settings unchanged for a few seconds before recording results. Threshold-cache rebuilding after calibration/settings/curve changes is one-time work and can produce a transient timing spike. USB polling remains up to 1000 Hz; battery scanning retains its stock-style interval.

The scanner caches exact raw ADC press/release thresholds in classic mode, computes normalized travel once in RT mode, and reuses it for debug output. Previous-key processing overlaps C57 discharge with interrupts enabled. Discharge/stabilization minimum delays are unchanged, and the final key is processed in the same pass. This pipeline still needs waveform and timing verification on physical JIS hardware; compilation alone does not establish 1000 Hz headroom.

### Grave Escape

In VIA/DIA → Any, assign `KC_GESC` or `0x7C16` to a key. DMK configures the output separately for each modifier. With no modifiers, the key sends Escape. With Alt, Ctrl, GUI or Shift held, that modifier's toggle selects Grave when off and Escape when on. Modifiers are preserved, so Shift + Grave normally produces `~` on a US layout, and Ctrl/Alt/GUI + Grave are sent as shortcuts. The OS layout and application settings determine the resulting character or action.

Under **HHKB Settings → Behavior → Grave Escape**, there are four toggles (**Always Escape with Alt / Ctrl / GUI / Shift**, all default off) plus **Ignore modifier in reports** (`None`, `Alt`, `Ctrl`, `GUI`). Each toggle applies to both sides of the modifier. When multiple modifiers are held, Escape takes priority if any active modifier's toggle is on. For example, with Ctrl off and Shift on, Ctrl + GESC sends Ctrl + Grave, while Ctrl + Shift + GESC sends Ctrl + Shift + Escape.

Physical modifiers, held HT modifiers, One-Shot modifiers and active `MK(...)` modifiers are considered. Choose the output on press and release that same output even if modifiers or settings change while held. Multiple GESC bindings share one held action until all are released. The overrides persist in EEPROM without increasing the record size or erasing existing calibration/keymaps. Reload the updated `via.json` to see the controls. The behavior is supplied by the HHKB module on Classic/Hybrid, ANSI/JIS, over USB or Hybrid Bluetooth.

### Calibration and bottom-out pressure fixes

Calibration accepts resting baselines from 20 to 2000 ADC counts, including switches below 100 counts. Finish validates the same baseline and peak bounds used at load time; an invalid capture leaves that key's previous range unchanged. The ADC peak must be at most 4095 and exceed baseline by more than 150 counts. The EEPROM format is unchanged.

During calibration, acquisition stores one frame (120 bytes for ANSI, 150 for JIS). Baseline/peak bookkeeping runs after acquisition with the OpAmp off, instead of extending each inter-key interval. This does not guarantee calibration meets a 1 ms deadline: check diagnostics on hardware. At a 1000 Hz target, calibration runs at 500 Hz to leave USB/VIA a service window; lower targets and battery scanning are unchanged. Finish restores the normal rate. Calibration Diagnostics messages are formatted in the USB task instead of the 1 KiB matrix-task stack. Pending monitor messages may coalesce; Print status still lists all missing keys. The special inter-scan OpAmp policy from the fork is not included.

Use **Print status to HID Console** to list `[CAL] missing:` positions during calibration or `[CAL] unchanged:` positions afterwards. These lists use physical keys only, including on JIS. Release every key before starting; press each to bottom-out with normal force, rather than squeezing harder after it stops moving. Check the missing list before Finish. Coordinates refer to matrix positions, not the current layer's keycodes.

**Bottom dead zone** in Rapid Trigger controls how far above bottom-out the release anchor stops following pressure. Range: 0.0–1.0 mm, default **0.5 mm**, in 0.1 mm steps. Relaxing finger pressure inside this zone no longer causes a release/re-press that restarts the OS repeat delay. A real upward movement beyond the zone plus release sensitivity still releases the key; the initial actuation point is unchanged. Zero restores the previous zero-width safeguard. Without a travel curve, millimetres are nominal values for 4 mm travel, as for the other RT settings.

The setting is saved in the former RT padding byte, guarded by a validity bit; record sizes and the compact format stay unchanged. Older records use the 0.5 mm default. Per-key profiles and actuation remain outside this integration. Hardware confirmation of long holds is still required; see [issue #11](https://github.com/aroum/dmk/issues/11).

### USB report diagnostics

Enable **Debug → USB Report Diagnostics** for one `[USB]` line per second while USB is connected and active. This toggle defaults off and is saved with the other debug flags. Counters run from boot independently of logging and are cumulative (uint32 rollover); compare their differences over the same A/B capture duration. Keyboard and consumer reports on the main HID interface are included; VIA/DIA and console traffic are excluded.

- `sub`: reports accepted for transmission by TinyUSB.
- `done`: HID IN transfer completions reported by TinyUSB. A completion does not prove the application processed the event.
- `busy`: a send was rejected despite the endpoint initially appearing ready; the report remains queued for retry. This is not a dropped report or a USB NAK count.
- `drop`: reports abandoned after the bounded enqueue retries while USB was mounted and active. This can lose a short tap even though a later state resync succeeds.
- `resync`: overflow-recovery snapshots scheduled after the report queue drained. Ordinary reconnect resends are not counted here.
- `q`: current report queue depth when sampled.

`sub` and `done` may differ while a transfer is in flight or after disconnect. No suspend/disconnect event lines are printed, and these events are not counted as enqueue drops. The counters are firmware report diagnostics, not bus packet-loss measurements. Recording HID Console traffic itself can affect timing; compare runs with identical logging enabled.

### Session-only USB phase control

USB SOF phase lock is enabled by default through `HHKB_SOF_LOCK=1`. Switch it under Debug for this session. EC console output shows the latest changed sample when USB can send it. See the [Classic ANSI measurements and JIS timing headroom](config.md#usb-sof-measurements-on-classic-ansi). VIA/DIA debug controls, including USB diagnostics, remain available.

For comparisons, use a scan-diagnostic build and **Debug → Polling Rate Diagnostics**. `[SCAN] actual` is matrix throughput, `work_max` is worst scan/publication duration, `miss` counts missed scan deadlines, and `q_full` counts failed matrix-queue submissions. The `usb`/`usb_loop` value is USB task-loop frequency, not USB polling/report rate. `[LAT] lock=0` means phase lock is disabled or not acquired; its age/error estimates still require USB-trace validation. `[VIA_DIAG] tx_fail` concerns VIA/DIA responses, not keyboard reports. These counters do not measure lost USB packets or prove end-to-end delivery; use a USB trace for bus-level failures. Keep console settings identical in A/B runs and discard the initial reacquisition interval.

### 1000 Hz scan timing

[Issue #8](https://github.com/aroum/dmk/issues/8) reports scan overruns on Hybrid ANSI in release `2026.11.22` and dev at `6ef2a5e`. Dev now places RT scan functions in RAM on ARM and processes the previous key during C57 discharge, preserving cached classic thresholds, ADC timeout handling and same-pass final-key processing. Discharge lasts at least 2 µs; release/mux selection to the next strobe lasts at least 4 µs. This extends the discharge interval; it needs hardware validation on Classic and JIS. `HHKB_SCAN_1KHZ` has been removed: timer scheduling is always available and VIA/DIA selects the USB rate up to 1000 Hz. Battery scan settings are unchanged.

Use `[RATE]` / `[SCAN]` to verify actual throughput: a 1 ms USB HID interval does not guarantee 1000 fresh matrix scans/s. The author's approximately 850 µs result is from their fork on Hybrid ANSI, not a measurement of this implementation. Compare builds with the optional emulator (MIT attribution and license: `keyboards/hhkb_pro/tools/LICENSE.scan_emu`):

```bash
uv run --with unicorn --with pyelftools keyboards/hhkb_pro/tools/scan_emu.py time build/hhkb-pro-script/dmk_hhkb_pro_stm32l072
```

Install `arm-none-eabi-nm` on PATH. The emulator estimates peripheral timing and instruction cost; use it for relative comparisons, not hardware timing guarantees. Calibration buffering and per-key RT profiles from the fork are not included.

### Hold-Tap configuration compatibility

DMK uses one `HT(hold, tap)` action internally; VIA/Vial Mod-Tap and Layer-Tap are converted to this format. Legacy source forms `HT(1, K_A)`, `HT(FN1, K_A)` and `HT(MOD_LSHIFT, K_A)` remain supported. New configs can use explicit `HT(MO(1), K_A)` or `HT(K_RSFT, K_RGUI)`. Use `KEY(...)` for custom HID aliases or numeric HID usages. See [Universal Hold-Tap](../../../../docs/en/keycodes.md#universal-hold-tap) for supported actions and encoding limits.

These fixes preserve readable legacy EEPROM records; no factory reset is required. Reassign keys that were already saved incorrectly. VIA cannot represent every native HT pair: ordinary key/key and tap-layer pairs read as unassigned, so configure those in source.

### Reset DMK data or return to stock Bank 1

In the [VIA](https://www.usevia.app/) / [DIA](https://htmlpreview.github.io/?https://github.com/aroum/dmk/blob/main/tools/dia.html), open **HHKB Settings** → **Debug**:

Set SW6 to OFF and enable **Arm reset / stock recovery**. Choose one of the following actions.

- **Erase DMK EEPROM and restart** clears recognized DMK calibration, curves, settings, Grave Escape flags, keymaps, macros and combos, then restarts DMK with compiled defaults. Bank 2 firmware and PFU boot metadata are retained. Default settings may be saved again after restart.
- **Return to stock Bank 1** preserves DMK EEPROM, updates PFU boot metadata and erases the first 128-byte vector page of DMK in Bank 2, as SW6 recovery does. Reinstall DMK through HHKB Keymap Tool to run it again.

To clear settings and then return to stock, click **Erase DMK EEPROM and restart**, reconnect VIA/DIA after DMK restarts, arm the controls again and click **Return to stock Bank 1**. There is no combined erase/recovery checkbox. Both buttons require arming and consume the armed state. Requests execute after a 150 ms acknowledgement delay; EEPROM cleanup failure prevents the standalone reset and can be retried after rearming.

EEPROM cleanup uses the SW5+SW6 routine and preserves factory PFU calibration. Previously overwritten PFU bytes require a same-board backup or the stock Keymap Tool recovery described in [backup and restore](backup-restore.md). Keep power connected until the operation completes. Reload the updated `via.json`: the old combined control is rejected, and Bottom dead zone now uses a separate command ID.

_(Note: in the current `via.json`, `Reset status` and `Settings EEPROM` read-only status rows are not exposed.)_ **Reset status** describes the firmware's internal state for the last command (`Ready`, `Armed`, `Resetting DMK...`, `Returning to Bank 1...`, `Restarting...`, `Set SW6 to OFF`, `Reset failed; retry`). USB disconnects during reboot, so the final status may disappear before VIA/DIA displays it. Verify the resulting PFU or DMK USB device after reconnecting.

## Hybrid only: Bluetooth controls and keycodes

### Media keys over Bluetooth

Hybrid routes consumer/media reports to the stock Nordic module when Bluetooth output is selected, including when powered by USB. Selecting USB output uses the normal USB consumer-report path.

The factory BLE report map supports **32 consumer usages**. These include volume up/down, mute, play/pause, next/previous track, stop, eject, brightness up/down, and browser/application controls. DMK encodes every usage in that map into Nordic's four consumer bitmask bytes (packet type `0x02`); it does not require changes to the Nordic firmware. The mapping is adapted from the MIT [l3tnun/hhkb_hybrid](https://github.com/l3tnun/hhkb_hybrid) reference and retains its attribution in [LICENSE.protocol](../../modules/hybrid/LICENSE.protocol).

Supported HID Consumer usage IDs (hexadecimal): `006F`, `0070`, `0030`, `00B7`, `00E2`, `00E9`, `00EA`, `00B8`, `0087`, `018A`, `0192`, `0088`, `0196`, `0221`, `0223`, `0224`, `0225`, `0226`, `0227`, `022A`, `00CD`, `00B5`, `00B6`, `0153`, `0154`, `0155`, `0206`, `00B2`, `00B3`, `00B4`, `0003`, `0152`.

Press and release reports share the ordered keyboard FIFO. Transport switches and sleep/OFF release both keyboard and consumer state. If the radio stalls and the FIFO fills, DMK resynchronizes the latest state of both report types, including releases. The existing consumer API sends one active usage at a time, as on USB; the four bytes do not mean all 32 buttons are simultaneously exposed by DMK.

### Bluetooth HID limits

The stock Nordic firmware in the official HHKB Hybrid ANSI A048 update exposes a keyboard report (ID 1) and four Consumer Control reports (IDs 2–5) over Bluetooth. Its BLE HID Report Map has no mouse report. Mouse Keys (pointer movement, buttons, and scrolling) therefore require a USB data connection. They can still reach the USB host while the keyboard's main output is set to Bluetooth.

Arbitrary Consumer usages outside the factory map, HID System Control reports, and mouse reports are not supported by this Bluetooth path. USB consumer handling is unchanged. DMK translates its keycodes into HID reports for the factory module.

Assign these after loading [via.json](../../via.json) in VIA/DIA:

- **BT Select 1–4** (`0x7E02`–`0x7E05`): select an existing bond.
- **BT Pair 1–4** (`0x7E06`–`0x7E09`): pair in the chosen slot.
- **BT Battery** (`0x7E0A`): show battery level on the orange LED.
- **BT Power** (`0x7E0B`): enter battery OFF/STOP; wake with PC5 or USB.
- **BT Sleep** (`0x7E0C`): enter battery sleep.
- **BT Pair Last** (`0x7E0D`): pair the last profile.
- **BT Profile** (`0x7E0E`): show the profile number in blue.
- **BT Next** (`0x7E0F`): select the next Bluetooth profile.
- **BT / USB** (`0x7E10`): switch between the last Bluetooth profile and USB.

### VIA/DIA settings unique to Hybrid

In the [VIA web app](https://www.usevia.app/), open **Settings → Show Design tab → Design → Load Draft Definition** and choose [via.json](../../via.json). Note that **HHKB Settings → Bluetooth** controls are intended for Hybrid builds only (the submenu itself is visible in `via.json` without a `showIf` guard). Vial supports keymap editing but cannot display custom controls.

- Battery matrix rate is fixed at an 11 ms target period (about 90.9 Hz); there is no battery scan-rate control.
- **Battery ADC oversampling 4x:** independent battery-mode toggle, off by default and saved in EEPROM. USB-powered operation uses the separate ADC oversampling setting, even when sending reports over Bluetooth. Older EEPROM records default this new setting to off.
- **Sleep after inactivity:** 0–60 minutes; default 30; 0 disables both inactivity and the 60-second disconnected-standby trigger. With Wake with matrix off, enters OFF directly; with it on, enters matrix-wake sleep. Manual sleep actions follow the same choice.
- **Power off after sleep:** 0/1/3/5/10/20/30/40/50/60 min; default 3, 0 never. Battery only. Visible only when Wake with matrix is enabled; saved in EEPROM independently of inactivity.
- **Wake with matrix:** off by default: sleep actions enter OFF directly. When enabled, sleep disables sensors and LEDs between matrix probes; a key or PC5 wakes the keyboard. Ordinary OFF always requires its guarded PC5 wake gesture. Critical-battery protection is independent.
- **Sleep matrix scan rate (Hz):** dropdown 1–10 Hz, step 1; default 1 Hz. Visible only with matrix wake enabled. Saved in EEPROM without changing calibration or keymaps; older records default to 1 Hz. Higher rates shorten the wait for key wake but may consume more power.

These sleep controls are Hybrid-only (including Type-S and JIS). Changes are saved automatically to EEPROM after about 0.5 seconds without further changes and survive a power cycle. Disabling matrix wake hides the scan rate and sleep-to-OFF timer without clearing their saved values; re-enabling it restores those choices. Classic does not expose or use these controls.

- **Select paired profile / Start pairing:** choose profiles 1–4; pairing may replace a bond.
- **Show battery level on orange LED / Show battery now:** enable and trigger battery flashes.
- **Blink orange on low battery:** once every 30 seconds at 15%; twice every 15 seconds at 5%. At 0%, the critical-battery warning below takes priority.
- **Blink blue while pairing:** 2 Hz while pending, 4 Hz while advertising.
- **Blink blue for active profile:** one to four flashes for profiles 1–4.
- **Battery level (%):** reports 0, 5, 15, or 100. `100` only means all low-battery threshold inputs are inactive.
- **PC5 short press / PC5 long press:** choose independent button actions; the choices and last profile are saved in EEPROM.

**Critical battery (Hybrid):** PB9 LOW on battery forces a steady orange warning even when the low-battery LED toggle is off. Matrix scanning stops; after 180 seconds or a PC5 hold of at least 2 seconds, DMK requests Nordic idle and enters deep STOP with PC5 disabled and reset-based wake on USB. This overrides configured PC5 actions and sleep/matrix-wake settings. Connecting USB or recovering PB9 HIGH cancels the warning. The configurable blink patterns above apply to noncritical battery warnings.

PB9, PB8, and PB7 provide the 0%, 5%, and 15% battery thresholds. DMK samples them once per second and sends stable changes to the stock nRF for the BLE Battery Service. One to four manual orange flashes indicate 0%, 5%, 15%, or above 15%. These are threshold bands, not precise charge measurements. Status patterns temporarily take priority over configured base LED modes.

## Enabling Debug Logging

### 1. Enable HID Console in the VIA Web App

1. Open the [VIA web application](https://www.usevia.app/).
2. Click the **Settings** gear icon in the top navigation bar.
3. Toggle on **Show HID Console tab**.
4. A new **HID Console** tab will appear in the top menu bar.

### 2. Enable Logging Channels in Keyboard Settings

1. Navigate to the **Configure** tab.
2. Open **HHKB Settings** → **Debug** submenu.
3. Toggle the desired logging flags:
   - **Analog Matrix Diagnostics** — prints state transition events (press/release) with matrix coordinates `(col, row)`, raw ADC count (`raw`), normalized value (`norm` from 0 to 1000 permille), and current key status.
   - **Calibration Diagnostics** — real-time progress bar and calibration stream: baseline capture, peak registration per key (`[CAL] R%u C%u peak: %u -> %u`), completion percentage `[CAL] [====================] 100% 60/60 R%u C%u peak=%u base=%u` (or `/69` for JIS), and save readiness notifications.

     > [!NOTE]
     > Switching between the **Configure** tab and **HID Console** does not interrupt or reset calibration — the state remains active in MCU RAM until _Finish and save_ is clicked. Console monitoring provides uninterrupted real-time visibility without having to manually refresh the status counter in the calibration menu.
   - **Polling Rate Diagnostics** — outputs periodic reports of the actual matrix scan rate and USB task frequency (e.g. `[RATE] matrix=1000 Hz, usb_loop=500 Hz`).
   - **VIA Telemetry Diagnostics** — prints incoming VIA/Vial requests, commands, and parameter modifications.
   - **EEPROM Write Diagnostics** — prints compressed EEPROM snapshot write/verify telemetry.

> [!TIP]
> You can save logs to a text file or clear the output area directly using the buttons in the upper-right corner of the **HID Console** tab in VIA.

---

## Non-linear EC Capacitive Sensor Response

The EC capacitive switch relies on a conical spring compressing against PCB sensing pads. The resulting capacitance change follows a distinctly non-linear response relative to physical key travel:

| Physical Key Travel | Sensor Value (% / ‰) | Mechanism Behavior & Physics                                      |
| ------------------- | -------------------- | ----------------------------------------------------------------- |
| **0 mm**            | **0%** (0 ‰)         | Key at rest (baseline level); conical spring fully retracted.     |
| **1 mm**            | **15%** (150 ‰)      | Initial rubber dome compression; slow initial capacitance growth. |
| **2 mm**            | **50%** (500 ‰)      | Peak tactile resistance (tactile bump).                           |
| **3 mm**            | **80%** (800 ‰)      | Tactile drop-off; spring rapidly compresses toward the PCB pads.  |
| **4 mm**            | **99%** (990–1000 ‰) | Bottom-out; maximum measurable capacitance (peak).                |

### DMK Defaults:

- **Default Actuation Point:** **75% of travel** (750 ‰, approximately 2.8 mm). The key triggers reliably right after collapsing the tactile dome, avoiding accidental triggers on light key rests.
- **Release Hysteresis:** **0.4 mm** (100 ‰). Provides a solid deadband preventing chatter or repeated triggers near the actuation boundary.
- **Rapid Trigger:** Disabled by default. Can be enabled on demand under **HHKB Settings → Rapid Trigger**.

USB soft-OFF keeps USB enumerated and VIA/DIA accessible, stops the matrix/sensors and blanks normal LEDs. Hold PC5 about 1 second and release to resume without reset; a 10-second hold cancels wake and repeats Nordic idle after the orange warning. Power off after sleep is battery-only; sleep itself is available on USB. Matrix wake and PC5 mappings keep their existing EEPROM settings.

## Compressed EEPROM storage

DMK uses one atomic snapshot for all four keymap layers, eight combos, the full macro buffer, calibration, travel curve parameters and VIA/DIA settings. This applies to Classic and Hybrid, ANSI and JIS, including Type-S. Hybrid-only settings remain exclusive to Hybrid.

Storage occupies **1,772 bytes**: two 880-byte slots and a 12-byte ownership/reset header. Each slot has a 20-byte header and up to 860 compressed payload bytes. Calibration stores each real key's baseline and peak as a lossless pair of 12-bit ADC values (216 bytes for ANSI settings including calibration; 243 for JIS). Empty matrix positions are omitted. Keymaps retain all 32 bits of every DMK keycode; byte-plane ordering and a bounded-window lossless codec compress repeated bytes. No keycodes, macro capacity or ADC precision are discarded. Compression runs only on save/load; scanning uses the existing RAM arrays.

A generation number, checksum and commit marker validate each snapshot. The previous snapshot remains intact until the replacement is complete. Writes are spread across storage polls, and unchanged snapshots are skipped. A failed EEPROM write is retried. If a configuration cannot compress into a slot, **Full: not saved** preserves the previous complete configuration; simplify macros/combos or the keymap before saving again. Do not disconnect power until **Settings EEPROM** reports **Saved (compressed)**. VIA/DIA status labels require switching menus or reloading the page to refresh.

Saving compresses in resumable slices of at most 512 source-byte reads per USB task pass. USB/VIA servicing continues between slices. Editing a keymap, combo, macro or calibration during compression restarts the unfinished snapshot; the previous committed slot remains valid. A normal startup reads the saved snapshot without repacking unchanged settings. The codec keeps 24 bytes of continuation state plus a flag, reuses the existing compressed buffer and allocates no raw snapshot or heap memory. The EEPROM format is unchanged.

The fragmented physical ranges are `0x08080480–0x080804FF`, `0x08080524–0x080806FF`, `0x08080D00–0x08080FFF`, `0x08081370–0x080813FF`, and `0x08081700–0x080817FF`. These avoid the known PFU keymap, factory sensor, Bluetooth configuration and boot/update metadata regions. Enrollment checks every candidate word: unknown nonzero data blocks writing with **Occupied: not saved**. ANSI and JIS ownership markers differ; one layout never reinterprets the other's records.

#### EEPROM Map (6,144 bytes, `0x08080000–0x080817FF`)

| Range                   | Size   | Stock (PFU: Classic ANSI, Hybrid ANSI/JIS)                                                                                  | DMK Status                                                                 |
| :---------------------- | :----- | :-------------------------------------------------------------------------------------------------------------------------- | :------------------------------------------------------------------------- |
| `0x08080000–0x080802FF` | 768 B  | Keymaps (6 × 128 B layers): Classic (ANSI) & Hybrid ANSI use `60 B` (`+0x01..0x3C`); Hybrid JIS uses `69 B` (`+0x01..0x45`) | Used by stock (58–59 B layer tails unused)                                 |
| `0x08080300–0x0808034F` | 80 B   | Factory identity (model, rev, serial, initial FW/BL)                                                                        | Used by stock (do not touch)                                               |
| `0x08080350–0x0808044F` | 256 B  | Update/keymap log (Classic up to `0x0372`, Hybrid ANSI up to `0x0444`, Hybrid JIS up to `0x0445`)                           | Used by stock (grows on PFU tool updates)                                  |
| `0x08080450–0x080804FF` | 176 B  | Empty (`0x00`)                                                                                                              | **Free on all versions** (`0x0480–0x04FF` used by DMK, 128 B)              |
| `0x08080500–0x08080523` | 36 B   | System flags (Classic: `0x050C`; Hybrid ANSI: `0x0508–0x0521`; Hybrid JIS: `0x0500–0x0521`)                                 | Used by stock                                                              |
| `0x08080524–0x080805FF` | 220 B  | Empty (`0x00`)                                                                                                              | **Free on all versions** (used by DMK)                                     |
| `0x08080600–0x08080FFF` | 2560 B | Empty (`0x00`)                                                                                                              | **Free on all versions** (`0x0600–0x06FF` and `0x0D00–0x0FFF` used by DMK) |
| `0x08081000–0x08081200` | 513 B  | Factory EC sensor tables (`128 × uint16_t`)                                                                                 | Used by stock (do not touch)                                               |
| `0x08081201–0x0808130F` | 271 B  | Empty (`0x00`)                                                                                                              | **Free on all versions** (unused reserve)                                  |
| `0x08081310–0x0808133F` | 48 B   | `0xAAAA` marker and current BL/App versions                                                                                 | Used by stock (updated on flash)                                           |
| `0x08081340–0x080813FF` | 192 B  | Empty (`0x00`)                                                                                                              | **Free on all versions** (`0x1370–0x13FF` used by DMK, 144 B)              |
| `0x08081400–0x080817FF` | 1024 B | Empty (`0x00`)                                                                                                              | **Free on all versions** (`0x1700–0x17FF` used by DMK, 256 B)              |

In total, **~4,447 bytes** of contiguous blocks are free from stock across all three versions (plus ~353 bytes in the 6 keymap layer tails); the current DMK layout uses **1,772 bytes** entirely within these free regions.

Legacy DMK1/DMK2 keymaps and old standalone calibration/settings records are not imported. Upgrading from that format requires an explicit DMK EEPROM wipe and reconfiguration/recalibration. Until wiped, old occupied regions block new writes. Use Debug → Erase DMK EEPROM and restart, or SW5+SW6 recovery; the latter also disables Bank 2. Valid compact snapshots remain readable. Legacy recognition remains only for ownership-checked cleanup, not migration. Factory data is never treated as free merely because no compact header exists. This does not reconstruct PFU bytes overwritten by old firmware; stock restoration may require a same-board backup or HHKB Keymap Tool.

Normal Bank 1 firmware updates should preserve the new storage because it avoids the known update metadata and stock keymap regions. This layout is a development implementation based on the available EEPROM map and Classic backup; it still needs a complete Hybrid/JIS EEPROM backup and hardware verification. Keep a [same-board EEPROM backup](backup-restore.md) before wiping old DMK settings, and verify Settings EEPROM after updating.

Analog Matrix Diagnostics samples telemetry at most once every 20 ms (50 Hz). Every matrix scan still processes every populated key. Rapid Trigger uses a cached raw reset threshold and combines normalization with state updates outside the reset zone. Inside that zone the inactive anchor is stored as zero until actuation arms the key again. Debug samples retain the exact normalized travel.

### Experimental scan flags

- `HHKB_SCAN_MODE_SPLIT=1` compiles separate acquisition loops for normal ADC operation and AUTOFF.
- `HHKB_SCAN_JIS_PACKED=1` uses packed row order on JIS and takes precedence over `HHKB_SCAN_ROW_ORDER`. See [Build](build.md) for the command.
