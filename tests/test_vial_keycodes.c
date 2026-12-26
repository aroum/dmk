#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "FreeRTOS.h"
#include "keys.h"
#include "vial.h"

TickType_t g_mock_ticks = 0;
const uint32_t keymap[1][60] = {{0}};
const size_t keymap_layers = 1;

void bootloader_jump(void) {}
static unsigned settings_erases, keymap_erases, resets;
static bool reset_allowed = true;
bool vial_keyboard_reset_allowed(void) { return reset_allowed; }
bool vial_keyboard_settings_reset(void) { ++settings_erases; return true; }
bool vial_keyboard_keymap_reset(void) { ++keymap_erases; return true; }
void platform_system_reset(void) { ++resets; }
void hhkb_enter_bank1(void) { assert(0 && "settings reset must stay in DMK"); }
int16_t keyboard_get_flat_key_index(uint8_t row, uint8_t col) {
    return row == 0 && col < 2 ? col : -1;
}
void keyboard_send_key(uint16_t key, bool pressed) { (void)key; (void)pressed; }
uint8_t hhkb_gesc_overrides(void) { return 0; }
uint8_t hhkb_gesc_ignore(void) { return 0; }
uint8_t usb_get_effective_modifiers(void) { return 0; }
void usb_press_key_suppressed(uint8_t key, uint8_t suppressed) { (void)key; (void)suppressed; }
void usb_set_suppressed_modifiers(uint8_t mask) { (void)mask; }
void oneshot_send_lazy_mods(void) {}
void oneshot_on_tap_key(void) {}
static bool s_mock_matrix[16][32] = {{0}};
bool matrix_is_pressed(uint8_t row, uint8_t col) {
    if (row < 16 && col < 32) return s_mock_matrix[row][col];
    return false;
}

// Forward declarations from vial.c
uint16_t to_via_keycode(uint32_t dmk_key);
uint32_t from_via_keycode(uint16_t via_key);
void vial_process_packet(uint8_t const *request, uint8_t *response);

static void test_keymap_buffer(void) {
    uint8_t packet[32] = {0x13, 0, 0, 6, 0, 4, 0, 5, 0, 6};
    uint8_t reply[32];
    vial_process_packet(packet, reply);
    assert(dynamic_keymap[0][0] == K_A && dynamic_keymap[0][1] == K_B);

    packet[0] = 0x12;
    memset(packet + 4, 0, 28);
    vial_process_packet(packet, reply);
    const uint8_t expected[] = {0, 4, 0, 5, 0, 1}; // Unmapped position reads as transparent.
    assert(memcmp(reply + 4, expected, sizeof(expected)) == 0);
}

static void test_mouse_keycodes(void) {
    const uint8_t mouse_keys[] = {
        MS_UP, MS_DOWN, MS_LEFT, MS_RIGHT,
        MS_BTN1, MS_BTN2, MS_BTN3, MS_BTN4, MS_BTN5,
        MS_WH_UP, MS_WH_DOWN, MS_WH_LEFT, MS_WH_RIGHT,
        MS_ACCEL0, MS_ACCEL1, MS_ACCEL2,
    };
    for (unsigned i = 0; i < sizeof(mouse_keys); i++) {
        uint8_t dmk_key = mouse_keys[i];
        uint16_t via_key = (i < 9 ? 0xCD : 0xD9 - 9) + i;
        assert(dmk_key == 0xF0 + i);
        assert(to_via_keycode(dmk_key) == via_key);
        assert(from_via_keycode(via_key) == dmk_key);

        uint8_t request[32] = {0x05, 0, 0, 0, 0, via_key};
        uint8_t response[32];
        vial_process_packet(request, response);
        assert(dynamic_keymap[0][0] == dmk_key);
        request[0] = 0x04;
        vial_process_packet(request, response);
        assert(response[4] == 0 && response[5] == via_key);
    }
    assert(K_MS_UP == MS_UP && K_BTN5 == MS_BTN5 && K_ACL2 == MS_ACCEL2);
}

#ifndef NO_MIDI
static void test_midi_keycodes(void) {
    const uint16_t keys[] = {
        MIDI_NOTE_C_SHARP_1, MIDI_SUSTAIN, MIDI_MODULATION, MIDI_PITCH_BEND_DOWN,
        MIDI_PITCH_BEND_UP, MIDI_OCTAVE_UP, MIDI_TRANSPOSE_DOWN, MIDI_CC_VAL_127(1),
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        uint16_t key = keys[i];
        uint8_t request[32] = {0x05, 0, 0, 0, key >> 8, key & 0xff};
        uint8_t response[32];
        vial_process_packet(request, response);
        assert(dynamic_keymap[0][0] == key);
        request[0] = 0x04;
        vial_process_packet(request, response);
        assert(response[4] == (key >> 8) && response[5] == (key & 0xff));
    }
}
#endif

int main(void) {
    test_keymap_buffer();
    test_mouse_keycodes();
#ifndef NO_MIDI
    test_midi_keycodes();
#endif
#ifdef TEST_WITH_GRAVE_ESCAPE
    assert(from_via_keycode(0x7e00) == K_NULL && to_via_keycode(0x7e01) == 0);
    assert(from_via_keycode(0x7c16u) == 0x7c16u && to_via_keycode(0x7c16u) == 0x7c16u);
#else
    assert(from_via_keycode(0x7e00) == 0x7e00 && to_via_keycode(0x7e01) == 0x7e01);
    assert(from_via_keycode(0x7c16u) == K_NULL && to_via_keycode(0x7c16u) == 0);
#endif
    for(unsigned i=0;i<16;++i){
        assert(from_via_keycode(0x5200|i)==TO(i));assert(to_via_keycode(TO(i))==(0x5200|i));
        assert(from_via_keycode(0x5240|i)==DF(i));assert(to_via_keycode(DF(i))==(0x5240|i));
    }
    assert(from_via_keycode(0x5210)==K_NULL && from_via_keycode(0x525f)==K_NULL);
    assert(from_via_keycode(0x52c0)==K_NULL && to_via_keycode(DF(16))==0);

    assert(to_via_keycode(MK(MOD_LCTRL|MOD_RSHIFT,K_A))==0);
    assert(to_via_keycode(HT(MK(MOD_LCTRL|MOD_RSHIFT,K_NULL),K_A))==0);
    assert(to_via_keycode(OS_MOD(MOD_LCTRL|MOD_RSHIFT))==0);

#ifdef DMK_GRAVE_ESCAPE
    assert(from_via_keycode(0x7c16) == 0x7c16);
    assert(to_via_keycode(0x7c16) == 0x7c16);
#endif
    for (unsigned mods = 1; mods < 32; ++mods) {
        if (!(mods & 15)) continue;
        uint32_t key = from_via_keycode(0x52a0 | mods);
        assert((key & 0xff000000) == DMK_OS && (key & 0x10000));
        assert(to_via_keycode(key) == (0x52a0 | mods));
    }

    // VIA bit 4 selects one side, never both. Test all modifier masks.
    for (unsigned mods = 0; mods < 32; ++mods) {
        uint8_t expected = (mods & 0x10) ? ((mods & 0x0F) << 4) : (mods & 0x0F);
        if (mods != 0) {
            uint16_t encoded = (uint16_t)((mods << 8) | 0x33);
            assert(from_via_keycode(encoded) == (uint32_t)MK(expected, K_SCLN));
            if (mods & 0x0F) assert(to_via_keycode(from_via_keycode(encoded)) == encoded);
        }
        uint16_t mt = (uint16_t)(0x2000 | (mods << 8) | 0x33);
        assert(from_via_keycode(mt) == (uint32_t)HT(MK(expected,K_NULL), K_SCLN));
        if (mods & 0x0F) assert(to_via_keycode(from_via_keycode(mt)) == mt);
    }
    assert(to_via_keycode((DMK_HT_LEGACY | (MOD_RCTRL << 8) | K_APP)) == 0x3165); // Existing EEPROM encoding.
    assert(to_via_keycode(0x40001065) == 0x3165); // Prior dev format.
    assert(to_via_keycode(HT(K_RCTL, K_APP)) == 0x3165); // Legacy static keymap.
    for (unsigned layer = 0; layer < 16; ++layer) {
        uint16_t lt = 0x4000 | (layer << 8) | 0x33;
        assert(from_via_keycode(lt) == (uint32_t)HT(MO(layer), K_SCLN));
        assert(to_via_keycode(from_via_keycode(lt)) == lt);
    }
    // Issue #6: LCTL(KC_SCLN) must not read back as RCTL(KC_SCLN).
    assert(from_via_keycode(0x0133) == MK(MOD_LCTRL, K_SCLN));
    assert(to_via_keycode(from_via_keycode(0x0133)) == 0x0133);
    assert(from_via_keycode(0x1133) == MK(MOD_RCTRL, K_SCLN));
    assert(to_via_keycode(from_via_keycode(0x1133)) == 0x1133);
    assert(from_via_keycode(0x0433) == MK(MOD_LALT, K_SCLN));
    assert(from_via_keycode(0x1433) == MK(MOD_RALT, K_SCLN));

    // Exercise the actual VIA write/read commands, not only conversion helpers.
    const uint16_t modified[] = {0x0133, 0x0233, 0x0433, 0x0833,
                                 0x32E7, 0x3165, 0x2104, 0x2204, 0x2404, 0x2804, 0x3E04, 0x3F04,
                                 0x1133, 0x1233, 0x1433, 0x1833, 0x0F33, 0x1E33, 0x1F33};
    for (unsigned i = 0; i < sizeof(modified) / sizeof(modified[0]); ++i) {
        uint8_t set[32] = {0x05, 0, 0, 0, modified[i] >> 8, modified[i] & 0xFF};
        uint8_t get[32] = {0x04, 0, 0, 0};
        uint8_t response[32] = {0};
        vial_process_packet(set, response);
        assert(dynamic_keymap[0][0] == from_via_keycode(modified[i]));
        vial_process_packet(get, response);
        assert(response[4] == (modified[i] >> 8) && response[5] == (modified[i] & 0xFF));
    }

    // 1. Media keys roundtrip
    assert(from_via_keycode(0x00A8) == K_MUTE);
    assert(to_via_keycode(K_MUTE) == 0x00A8);

    assert(from_via_keycode(0x00A9) == K_VOLU);
    assert(to_via_keycode(K_VOLU) == 0x00A9);

    assert(from_via_keycode(0x00AA) == K_VOLD);
    assert(to_via_keycode(K_VOLD) == 0x00AA);

    assert(from_via_keycode(0x00AB) == K_MNXT);
    assert(to_via_keycode(K_MNXT) == 0x00AB);

    assert(from_via_keycode(0x00AC) == K_MPRV);
    assert(to_via_keycode(K_MPRV) == 0x00AC);

    assert(from_via_keycode(0x00AD) == K_MSTP);
    assert(to_via_keycode(K_MSTP) == 0x00AD);

    assert(from_via_keycode(0x00AE) == K_MPLY);
    assert(to_via_keycode(K_MPLY) == 0x00AE);

    assert(from_via_keycode(0x00B2) == K_CALC);
    assert(to_via_keycode(K_CALC) == 0x00B2);

    assert(from_via_keycode(0x00BD) == K_BRIU);
    assert(to_via_keycode(K_BRIU) == 0x00BD);

    assert(from_via_keycode(0x00BE) == K_BRID);
    assert(to_via_keycode(K_BRID) == 0x00BE);

    // Full consumer block roundtrip: 0x00A8..0x00BE share one table.
    for (uint16_t v = 0x00A8; v <= 0x00BE; v++) {
        uint32_t k = from_via_keycode(v);
        assert((k & 0xFF000000u) == DMK_CONSUMER);
        assert(to_via_keycode(k) == v);
    }

    // 2. System keys roundtrip
    assert(from_via_keycode(0x00A5) == K_PWR);
    assert(to_via_keycode(K_PWR) == 0x00A5);

    assert(from_via_keycode(0x00A6) == K_SLEP);
    assert(to_via_keycode(K_SLEP) == 0x00A6);

    assert(from_via_keycode(0x00A7) == K_WAKE);
    assert(to_via_keycode(K_WAKE) == 0x00A7);

    // 3. RGB keys must NEVER collide with media keys
    assert(from_via_keycode(0x7820) == K_RGB_TOGG);
    assert(to_via_keycode(K_RGB_TOGG) == 0x7820);

    assert(from_via_keycode(0x7821) == K_RGB_NEXT);
    assert(to_via_keycode(K_RGB_NEXT) == 0x7821);

    assert(from_via_keycode(0x7822) == K_RGB_PREV);
    assert(to_via_keycode(K_RGB_PREV) == 0x7822);

    assert(from_via_keycode(0x7823) == K_RGB_HUI);
    assert(to_via_keycode(K_RGB_HUI) == 0x7823);

    // Ensure K_RGB_* is definitely not in the media range 0x00A5..0x00BE
    assert(to_via_keycode(K_RGB_NEXT) != 0x00A8);
    assert(to_via_keycode(K_RGB_HUI) != 0x00AA);

    // 4. Bootloader
    assert(from_via_keycode(0x7C00) == K_BOOTLOADER);
    assert(from_via_keycode(0x5C00) == K_BOOTLOADER);
    assert(to_via_keycode(K_BOOTLOADER) == 0x7C00);

    // 5. Test Matrix State packing (VIA_SUB_SWITCH_MATRIX_STATE)
    // Press key at Row 1, Col 3 (Key '1' on HHKB: col in 0..7 range)
    s_mock_matrix[1][3] = true;
    uint8_t req[32] = {0x02, 0x03, 0x00}; // GET_KEYBOARD_VALUE, id_switch_matrix_state, row_offset=0
    uint8_t resp[32] = {0};
    vial_process_packet(req, resp);
    assert(resp[0] == 0x02);
    assert(resp[1] == 0x03);
    assert(resp[2] == 0x00); // Echoed offset
    // Row 0 has 2 bytes: resp[3], resp[4] (no keys pressed)
    assert(resp[3] == 0x00);
    assert(resp[4] == 0x00);
    // Row 1 has 2 bytes: resp[5] (high byte: cols 8..15), resp[6] (low byte: cols 0..7)
    // Col 3 is bit 3 of the low byte (1 << 3 = 0x08)
    assert(resp[5] == 0x00);
    assert(resp[6] == 0x08);

    // Also press key at Row 1, Col 11 (Key '8' on HHKB: col in 8..15 range -> bit 3 of high byte)
    s_mock_matrix[1][11] = true;
    memset(resp, 0, sizeof(resp));
    vial_process_packet(req, resp);
    assert(resp[5] == 0x08); // High byte has bit (11 - 8) = bit 3 set
    assert(resp[6] == 0x08); // Low byte still has bit 3 set

    memset(req, 0, sizeof(req));
    req[0] = 0x07;
    req[2] = 38; // Reset button
    req[3] = 1;
    vial_process_packet(req, resp);
    assert(resp[0] == 0xFF);
    req[2] = 37; // Arm reset
    vial_process_packet(req, resp);
    assert(resp[0] == 0x07);
    req[2] = 38;
    reset_allowed = false;
    vial_process_packet(req, resp);
    assert(resp[0] == 0xFF);
    vial_eeprom_task();
    assert(settings_erases == 0 && keymap_erases == 0 && resets == 0);
    reset_allowed = true;
    req[2] = 37;
    vial_process_packet(req, resp);
    req[2] = 38;
    vial_process_packet(req, resp);
    assert(resp[0] == 0x07);
    vial_eeprom_task();
    assert(settings_erases == 0 && keymap_erases == 0 && resets == 0);
    g_mock_ticks += 150;
    vial_eeprom_task();
    assert(settings_erases == 1 && keymap_erases == 1 && resets == 1);

    puts("vial keycode translation tests passed");
    return 0;
}
