#include <assert.h>
#include <string.h>

#include "app_usb_hid.h"
#include "gamepad.h"
#include "hooks.h"
#include "keys.h"
#include "midi.h"

static gamepad_state_t report;
static unsigned gamepad_count, midi_count;
static uint8_t midi_message[3];
static bool allow_gamepad = true;

bool hooks_dispatch_gamepad_report(int8_t *x, int8_t *y, int8_t *z, int8_t *rz, int8_t *rx,
                                   int8_t *ry, uint8_t *hat, uint32_t *buttons) {
    (void)y; (void)z; (void)rz; (void)rx; (void)ry; (void)hat; (void)buttons;
    if (*x == 127)
        *x = 100;
    return allow_gamepad;
}

bool USB_HID_SendGamepadReport(int8_t x, int8_t y, int8_t z, int8_t rz, int8_t rx, int8_t ry,
                               uint8_t dpad, uint32_t buttons) {
    report = (gamepad_state_t){.x = x, .y = y, .z = z, .rz = rz, .rx = rx, .ry = ry, .dpad = dpad, .buttons = buttons};
    ++gamepad_count;
    return true;
}

void hooks_dispatch_midi_send(const uint8_t *msg, uint8_t len) {
    assert(len == sizeof(midi_message));
    memcpy(midi_message, msg, len);
    ++midi_count;
}

int main(void) {
    gamepad_init();
    assert(gamepad_process_key(GP_DPAD_UP, true));
    assert(gamepad_process_key(GP_DPAD_RIGHT, true) && report.dpad == GAMEPAD_DPAD_UP_RIGHT);
    assert(gamepad_process_key(GP_DPAD_UP, false) && report.dpad == GAMEPAD_DPAD_RIGHT);
    assert(gamepad_process_key(GP_DPAD_RIGHT, false) && report.dpad == GAMEPAD_DPAD_CENTER);
    assert(gamepad_process_key(GP_BTN32, true) && report.buttons == UINT32_C(0x80000000));
    assert(gamepad_process_key(GP_BTN32, false) && report.buttons == 0);
    assert(gamepad_process_key(GP_LX_R, true) && report.x == 100 && gamepad_get_state()->x == 127);
    allow_gamepad = false;
    unsigned sent = gamepad_count;
    assert(gamepad_process_key(GP_LX_R, false) && gamepad_count == sent);

    dmk_midi_init();
    assert(dmk_midi_process_keycode(MIDI_NOTE_C_0, true));
    assert(midi_count == 1 && midi_message[0] == 0x90 && midi_message[1] == 24 && midi_message[2] == 127);
    assert(dmk_midi_process_keycode(MIDI_NOTE_C_0, true) && midi_count == 1);
    assert(dmk_midi_process_keycode(MIDI_OCTAVE_UP, true));
    assert(dmk_midi_process_keycode(MIDI_NOTE_C_0, false));
    assert(midi_count == 2 && midi_message[0] == 0x80 && midi_message[1] == 24 && midi_message[2] == 0);
    assert(dmk_midi_process_keycode(UINT32_C(0x21000764), true));
    assert(midi_count == 3 && midi_message[0] == 0xB0 && midi_message[1] == 7 && midi_message[2] == 100);
    assert(dmk_midi_process_keycode(UINT32_C(0x21000764), false) && midi_message[2] == 0);

    assert(dmk_midi_process_keycode(MIDI_CHANNEL_1 + 2, true));
    assert(dmk_midi_process_keycode_velocity(MIDI_NOTE_C_0, true, 48));
    assert(midi_message[0] == 0x92 && midi_message[1] == 36 && midi_message[2] == 48);
    assert(dmk_midi_process_keycode(MIDI_CHANNEL_UP, true));
    assert(dmk_midi_process_keycode(MIDI_TRANSPOSE_UP, true));
    assert(dmk_midi_process_keycode_velocity(MIDI_NOTE_C_0, false, 0));
    assert(midi_message[0] == 0x82 && midi_message[1] == 36 && midi_message[2] == 0);
    assert(dmk_midi_process_keycode(MIDI_NOTE_C_0, true));
    assert(midi_message[0] == 0x93 && midi_message[1] == 37 && midi_message[2] == 127);

#ifdef DMK_MIDI_MATRIX_NOTE_HOLDS
    // Two physical keys can resolve to the same C when switching octave layers.
    sent = midi_count;
    assert(dmk_midi_process_matrix_keycode(MIDI_NOTE_C_3, true));
    assert(midi_count == sent + 1 && midi_message[0] == 0x93 && midi_message[1] == 73);
    assert(dmk_midi_process_matrix_keycode(MIDI_NOTE_C_3, true));
    assert(dmk_midi_process_matrix_keycode(MIDI_NOTE_C_3, false));
    assert(midi_count == sent + 1);
    assert(dmk_midi_process_matrix_keycode(MIDI_NOTE_C_3, false));
    assert(midi_count == sent + 2 && midi_message[0] == 0x83 && midi_message[1] == 73);
#endif
}
