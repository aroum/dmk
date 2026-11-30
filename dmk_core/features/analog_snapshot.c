#include "analog_snapshot.h"
#include "config.h"

#include <string.h>

volatile uint8_t analog_snapshot_state;
uint8_t analog_snapshot_data[MATRIX_ROWS * MATRIX_COLS];

bool analog_snapshot_via(const uint8_t *request, uint8_t *response) {
    if (request[0] != 0x08 || request[1] != 0xAC)
        return false;

    switch (request[2]) {
    case 1: // Request one scan and advertise the matrix geometry.
        if (analog_snapshot_state != ANALOG_SNAPSHOT_CAPTURING)
            analog_snapshot_state = ANALOG_SNAPSHOT_REQUESTED;
        response[3] = 1; // Protocol version, distinct from the request echo.
        response[4] = MATRIX_ROWS;
        response[5] = MATRIX_COLS;
        return true;
    case 2: { // Read a page of the completed snapshot.
        bool ready = analog_snapshot_state == ANALOG_SNAPSHOT_READY;
        response[4] = 1;
        response[5] = ready;
        size_t offset = request[3];
        if (ready && offset < sizeof(analog_snapshot_data)) {
            __atomic_signal_fence(__ATOMIC_ACQUIRE);
            size_t count = sizeof(analog_snapshot_data) - offset;
            if (count > 26)
                count = 26;
            memcpy(&response[6], &analog_snapshot_data[offset], count);
        }
        return true;
    }
    default:
        return false;
    }
}
