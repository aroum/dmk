#pragma once

#include <stdbool.h>
#include <stdint.h>

// Experimental battery weak sleep: match Hybrid's release/disconnect/reconnect
// policy using Studio's UART protocol. The radio task completes its stop-link
// handoff before the idle hook may enter STM32L433 STOP2. Key wake reconnects the
// selected bonded profile; automatic pairing and bond deletion are never used.
// The separate Hybrid power-button/deep-off stage is not implemented here.
// STUDIO_DEEP_SLEEP enables this path. LPTIM probes all columns every ~20 ms
// and feeds the watchdog. Hardware power savings still require measurement.

// This deliberately pauses RTOS time (as the existing Hybrid OFF path does);
// it is not general-purpose FreeRTOS tickless idle. Peripheral quiescence and
// BLE/PS2/pad behavior across long sleeps still need hardware validation.
// STUDIO_SLEEP_DIAGNOSTICS adds a bounded ~5 s probe window with LED markers:
// red LED1 = LPTIM setup; alternating blue LED1/2 = probing; white LED3 =
// restoring clocks; green LED3 = clocks restored; green LED4 = returning.
// Green transitions may be brief because the radio task owns normal LEDs.
#ifdef STUDIO_DEEP_SLEEP
void studio_power_restore_clocks(void);
#endif

// Vial settings slots (indices into vial_storage.data.settings[]).
#define STUDIO_POWER_SAVING_SETTING 23
#define STUDIO_SLEEP_MINUTES_SETTING 19
#define STUDIO_MATRIX_WAKE_SETTING 20

bool studio_power_saving_enabled(void);
uint8_t studio_power_sleep_minutes(void);
bool studio_power_matrix_wake(void);

// Radio-owner handshake. Without STUDIO_DEEP_SLEEP, requested is always false.
bool studio_power_sleep_requested(void);
void studio_power_request_sleep(void);
void studio_power_radio_asleep(bool asleep);
// Four read-only bytes appended to Studio radio diagnostic status.
void studio_power_diagnostics(uint8_t data[4]);

// Mark user activity (called from the matrix-change hook).
void studio_power_activity(void);

// Call from keyboard_platform_tick(): USB suspend/resume LED handling.
void studio_power_tick(void);

// Call from platform_idle_hook() instead of __WFI(). Enters STOP2 when the
// idle timeout has elapsed, otherwise sleeps normally.
void studio_power_idle(void);
