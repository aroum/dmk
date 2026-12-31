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

static void test_combo_protocol(void) {
    uint8_t reply[32];
    uint8_t request[32] = {0x01};
    vial_process_packet(request, reply);
#ifdef VIA_PROTOCOL_VERSION
    assert(reply[0] == 0x01 && reply[2] == VIA_PROTOCOL_VERSION);
#else
    assert(reply[0] == 0x01 && reply[2] == 9);
#endif

    const uint8_t combo[10] = {4, 0, 5, 0, 0, 0, 0, 0, 40, 0};
    request[0] = 0xFE;
    request[1] = 0x0D;
    request[2] = 4;
    memcpy(request + 4, combo, sizeof(combo));
    memcpy(request + 14, "DMKC", 4);
    request[18] = 1;
    vial_process_packet(request, reply);
    assert(reply[0] == 0 && reply[11] == 1 && memcmp(reply + 12, "DMKC", 4) == 0);
    assert(vial_combo_scope(0) == 1);

    request[18] = 2;
    vial_process_packet(request, reply);
    assert(reply[0] == 1 && vial_combo_scope(0) == 1);

    request[2] = 3;
    vial_process_packet(request, reply);
    assert(reply[0] == 0 && reply[11] == 1 && memcmp(reply + 1, combo, sizeof(combo)) == 0);

    memset(request + 14, 0, 5);
    vial_process_packet(request, reply);
    assert(reply[0] == 0 && reply[11] == 0 && memcmp(reply + 1, combo, sizeof(combo)) == 0);
    assert(vial_combo_scope(0) == 1);

    request[2] = 4;
    vial_process_packet(request, reply);
    assert(reply[0] == 0 && vial_combo_scope(0) == 0);

    const uint8_t matrix_combo[10] = {1, 0, 2, 0, 0, 0, 0, 0, 40, 0};
    memcpy(request + 4, matrix_combo, sizeof(matrix_combo));
    memcpy(request + 14, "DMKC", 4);
    request[18] = VIAL_COMBO_MATRIX | 1;
    request[19] = VIAL_COMBO_MATRIX;
    vial_process_packet(request, reply);
    assert(reply[0] == 0 && reply[11] == (VIAL_COMBO_MATRIX | 1) && reply[16] == VIAL_COMBO_MATRIX);
    assert(vial_combos[0].input[0] == vial_combo_matrix_key(0, 0));

    request[4] = 2; /* duplicate physical position */
    vial_process_packet(request, reply);
    assert(reply[0] == 1 && vial_combos[0].input[0] == 1);
    memset(request + 14, 0, 6);
    vial_process_packet(request, reply);
    assert(reply[0] == 1 && vial_combo_scope(0) == (VIAL_COMBO_MATRIX | 1));
    request[2] = 3;
    vial_process_packet(request, reply);
    const uint8_t empty[10] = {0};
    assert(reply[0] == 0 && memcmp(reply + 1, empty, sizeof(empty)) == 0);
}

int main(void) {
    uint8_t reply[32];
    vial_init();
    test_combo_protocol();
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
