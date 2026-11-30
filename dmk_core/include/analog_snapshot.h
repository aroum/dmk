#ifndef DMK_ANALOG_SNAPSHOT_H
#define DMK_ANALOG_SNAPSHOT_H

#include <stdbool.h>
#include <stdint.h>

enum { ANALOG_SNAPSHOT_IDLE, ANALOG_SNAPSHOT_REQUESTED, ANALOG_SNAPSHOT_CAPTURING, ANALOG_SNAPSHOT_READY };

extern volatile uint8_t analog_snapshot_state;
extern uint8_t analog_snapshot_data[];

static inline bool analog_snapshot_begin(void) {
    if (analog_snapshot_state != ANALOG_SNAPSHOT_REQUESTED)
        return false;
    analog_snapshot_state = ANALOG_SNAPSHOT_CAPTURING;
    return true;
}

static inline void analog_snapshot_publish(void) {
    __atomic_signal_fence(__ATOMIC_RELEASE);
    analog_snapshot_state = ANALOG_SNAPSHOT_READY;
}

static inline uint8_t analog_snapshot_value(uint16_t travel, bool down) {
    unsigned percent = !down && travel < 50 ? 0 : travel / 10;
    if (percent > 100)
        percent = 100;
    return (uint8_t)(percent | (down ? 0x80 : 0));
}

bool analog_snapshot_via(const uint8_t *request, uint8_t *response);

#endif
