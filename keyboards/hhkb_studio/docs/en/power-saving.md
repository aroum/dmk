# Experimental battery weak sleep

Weak sleep is enabled by default (`STUDIO_DEEP_SLEEP` in `config.h`), with an
inactivity timeout defaulting to 30 minutes. This implements the Hybrid-style
radio policy using Studio's UART protocol; it does not implement Hybrid's later
power-button/deep-off stage. Core files and shared drivers are unchanged.

On battery, enable Power saving and Matrix wake in DIA/Vial, then select the
sleep timeout in minutes. Zero disables the automatic timeout. The remappable
Sleep key (0x7E0C) requests weak sleep after keys are released; it still requires
Power saving and Matrix wake. USB power prevents this sleep path.

The radio task sends released HID reports, stops the link/advertising with the
existing non-erasing command (1/sub 6), and services UART replies for at least
350 ms before permitting STOP2. This interval follows Studio profile switching;
it is a settling interval, not a verified radio acknowledgement. A conflicting
connected/advertising report during settling cancels sleep. Automatic reconnect,
battery updates and bond-mask polling are suppressed while logically asleep.

A matrix press wakes the CPU and requests ordinary selection of the remembered
profile. It never requests pairing or deletes bonds. Empty profiles remain
empty. USB attachment resumes the existing USB/BLE output preference. Explicit
profile and pairing actions override sleep. Allow BLE time to reconnect: a
short wake keystroke may only wake the keyboard, rather than reach the host.

All rows remain asserted for wake detection. EXTI-backed columns retain a press
edge; conflicting columns are level-probed by LPTIM at approximately 20 ms.
Very short taps between probes can still be missed. PLL, timer and interrupt
state are restored before returning to tasks. Other peripheral IRQs can briefly
resume tasks without reconnecting BLE or cancelling logical sleep.

## Build and diagnose

The default build already enables weak sleep. Add `STUDIO_RADIO_DIAGNOSTICS`
only when you want to read the status endpoint:

```sh
./build_all.sh -b hhkb_studio \
  -d STUDIO_RADIO_DIAGNOSTICS \
  --build-dir build/hhkb-studio-weak-sleep
```

Flash the generated `.main.bin` through the existing Studio recovery/update
procedure. That diagnostic flag does **not** enable the five-second auto-return.
`STUDIO_SLEEP_DIAGNOSTICS` is a separate optional bring-up flag: alternating
blue LEDs and a bounded approximately five-second probe window. Leave it out
when testing persistent weak sleep and BLE disconnection.

After a battery test, reconnect USB without resetting/reflashing, close DIA/Vial,
and read status:

```sh
uv run --with hidapi python3 keyboards/hhkb_studio/tools/power_status.py
```

This sends GET only. It reports actual power settings, selected profile, radio
sleep state, STOP-attempt count and the last STOP exit reason. USB attachment
itself wakes the board, so the current radio state can already be awake. A
nonzero attempt count proves the STOP/WFI path was reached, not actual low
current; use a current measurement for that. The count wraps at 65536 and resets
on reboot. In radio diagnostic protocol 1/page 0, byte 27 is 0xA0 | radio state
(0 awake, 1 settling, 2 asleep), byte 28 permits STOP, bytes 29–30 count attempts
little-endian, and byte 31 is the exit reason (1 key, 2 USB, 3 other IRQ, 4 bounded
diagnostic). Trace kind 6 records radio sleep transitions, without key contents.

Host tests cover handoff, cancellation, all profiles, empty slots, USB routing,
clock/IRQ sequencing, spurious interrupts and disabled-build behavior.

Hardware testing on Studio ANSI PD-ID100B confirmed battery BLE disconnection,
physical A wake, profile 1 reconnection and resumed typing. The reported status
recorded one STOP attempt with a matrix-key exit. A subsequent two-Mac test
confirmed USB output, explicit BLE selection, and continued BLE operation after
USB removal. Cable transitions preserve an existing BLE connection and restart
the inactivity timer instead of restarting the profile or immediately sleeping.

Electrical STOP residency/current reduction, timer-polled short taps and
pads/stick after long sleep still need measurement or specific hardware checks.
RTOS time freezes inside the STOP loop; this is not general-purpose tickless idle.
