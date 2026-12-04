#include <stdint.h>
#include <assert.h>
#include <string.h>

#include "keys.h"
#include "vial.h"

TickType_t g_mock_ticks;
const uint32_t keymap[1][NUM_KEYS] = {{K_A}};
const size_t keymap_layers = 1;

void bootloader_jump(void) {}
int16_t keyboard_get_flat_key_index(uint8_t row, uint8_t col) {
    return row == 0 && col == 0 ? 0 : -1;
}
bool matrix_is_pressed(uint8_t row, uint8_t col) {
    (void)row;
    (void)col;
    return false;
}
void keyboard_send_key(uint16_t key, bool pressed) {
    (void)key;
    (void)pressed;
}

static uint16_t setting(uint8_t command, uint16_t id, uint16_t value, uint8_t *reply) {
    const uint8_t request[32] = {0xFE, command, id & 255, id >> 8, value & 255, value >> 8};
    vial_process_packet(request, reply);
    return reply[1] | ((uint16_t)reply[2] << 8);
}

int main(void) {
    uint8_t reply[32];
    vial_init();
    setting(9, 6, 0, reply);
    assert(reply[0] == 7 && reply[1] == 0);
    setting(9, 25, 0, reply);
    assert(reply[0] == 255 && reply[31] == 255);
    assert(setting(10, 7, 0, reply) == 200 && reply[0] == 0);
    setting(11, 7, 350, reply);
    assert(reply[0] == 0 && vial_settings_value(VIAL_QS_TAPPING_TERM, 200) == 350);
    assert(setting(10, 7, 0, reply) == 350 && reply[0] == 0);
    setting(11, 22, 0xFF01, reply);
    assert(reply[0] == 0 && vial_settings_value(VIAL_QS_PERMISSIVE_HOLD, 0) == 1);
    setting(11, 22, 2, reply);
    assert(reply[0] == 255 && vial_settings_value(VIAL_QS_PERMISSIVE_HOLD, 0) == 1);
    setting(11, 10, 0, reply);
    assert(reply[0] == 255);
    setting(10, 65535, 0, reply);
    assert(reply[0] == 255);
    dynamic_keymap[0][0] = K_B;
    setting(12, 0, 0, reply);
    assert(vial_settings_value(VIAL_QS_TAPPING_TERM, 200) == 200 && dynamic_keymap[0][0] == K_B);
}
