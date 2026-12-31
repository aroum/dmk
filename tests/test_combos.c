/* Coverage for combos_process_event(), which had none.
 *
 * It buffers a press only when the key takes part in a combo. With no
 * combo configured it must report "not handled" so the caller sends the
 * key immediately, and it must still flush anything left in the buffer.
 * These checks cover that zero-delay bypass and a configured two-key
 * combo firing, releasing and leaving no buffered state behind.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "FreeRTOS.h"
#include "keys.h"
#include "combos.h"
#include "vial.h"

TickType_t g_mock_ticks;

/* combos.c collaborators. */
static unsigned sent_down, sent_up, lookup_count;
static uint32_t last_sent_key;
static uint8_t active_layer;

uint32_t layers_lookup_key(uint8_t row, uint8_t col) {
    ++lookup_count;
    /* Row 0 col 0 is A, row 0 col 1 is B, everything else C. */
    if (row == 0 && col == 0) return active_layer == 2 ? K_C : K_A;
    if (row == 0 && col == 3) return K_A;
    if (row == 0 && col == 1) return K_B;
    return K_C;
}
uint8_t layers_get_active(void) { return active_layer; }
uint32_t keyboard_resolve_pressed_key(uint8_t row, uint8_t col) {
    return layers_lookup_key(row, col);
}
void oneshot_on_key_press(uint32_t key) { (void)key; }
void process_key_event(uint8_t row, uint8_t col, uint32_t key, bool pressed) {
    (void)row; (void)col;
    last_sent_key = key;
    if (pressed) ++sent_down; else ++sent_up;
}

/* vial_combos is a macro over this storage object. */
vial_storage_t vial_storage;

/* Keycode translation is covered by test_vial_keycodes; stub the two entry
 * points combos.c needs so this test stays about buffering behaviour. */
uint16_t to_via_keycode(uint32_t dmk_key) {
    switch (dmk_key) {
    case K_A: return 0x04;
    case K_B: return 0x05;
    case K_C: return 0x06;
    case K_ENT: return 0x28;
    default: return 0;
    }
}
uint32_t from_via_keycode(uint16_t via_key) {
    switch (via_key) {
    case 0x04: return K_A;
    case 0x05: return K_B;
    case 0x06: return K_C;
    case 0x28: return K_ENT;
    default: return K_NULL;
    }
}

static void reset(void) {
    memset(&vial_storage, 0, sizeof(vial_storage));
    sent_down = sent_up = lookup_count = 0;
    last_sent_key = 0;
    active_layer = 0;
    g_mock_ticks = 100;
    combos_init();
}

int main(void) {
    /* 1. No combo configured: presses are not handled here, nothing buffers,
     *    and the fast path does not need a keymap lookup per press. */
    reset();
    for (unsigned i = 0; i < 4; ++i) {
        assert(!combos_process_event(0, 0, true, g_mock_ticks));
        assert(!combos_has_active());
        assert(combos_check_timeouts(g_mock_ticks) == portMAX_DELAY);
        assert(!combos_process_event(0, 0, false, g_mock_ticks));
        g_mock_ticks += 10;
    }
    assert(lookup_count == 0);
    assert(sent_down == 0 && sent_up == 0); /* caller sends, not combos.c */

    /* 2. A configured combo still buffers, fires and releases. A+B -> Enter. */
    reset();
    vial_combos[0].input[0] = 0x04; /* VIA KC_A */
    vial_combos[0].input[1] = 0x05; /* VIA KC_B */
    vial_combos[0].output = 0x28;   /* VIA KC_ENTER */

    assert(combos_process_event(0, 0, true, g_mock_ticks)); /* A buffered */
    assert(combos_has_active());
    assert(sent_down == 0);
    assert(combos_process_event(0, 1, true, g_mock_ticks)); /* B completes it */
    assert(sent_down == 1 && last_sent_key == K_ENT);

    assert(combos_process_event(0, 0, false, g_mock_ticks)); /* release A */
    assert(sent_up == 1 && last_sent_key == K_ENT);
    assert(combos_process_event(0, 1, false, g_mock_ticks)); /* release B */

    /* 3. A key outside every combo keeps the fast path while combos exist,
     *    and flushes a pending buffered key first. */
    reset();
    vial_combos[0].input[0] = 0x04;
    vial_combos[0].input[1] = 0x05;
    vial_combos[0].output = 0x28;
    assert(combos_process_event(0, 0, true, g_mock_ticks)); /* A buffered */
    assert(combos_has_active());
    assert(!combos_process_event(0, 2, true, g_mock_ticks)); /* C bypasses */
    assert(sent_down == 1 && last_sent_key == K_A);          /* A flushed */
    assert(!combos_has_active());

    /* 4. Buffered key released before the combo term flushes as a tap. */
    reset();
    vial_combos[0].input[0] = 0x04;
    vial_combos[0].input[1] = 0x05;
    vial_combos[0].output = 0x28;
    assert(combos_process_event(0, 0, true, g_mock_ticks));
    assert(!combos_process_event(0, 0, false, g_mock_ticks));
    assert(sent_down == 1 && last_sent_key == K_A);
    assert(!combos_has_active());

    /* 5. Combo term expiry flushes the buffered key. */
    reset();
    vial_combos[0].input[0] = 0x04;
    vial_combos[0].input[1] = 0x05;
    vial_combos[0].output = 0x28;
    assert(combos_process_event(0, 0, true, g_mock_ticks));
    assert(combos_check_timeouts(g_mock_ticks) != portMAX_DELAY); /* pending */
    assert(sent_down == 0);
    combos_check_timeouts(g_mock_ticks + 1000);                   /* expired */
    assert(sent_down == 1 && last_sent_key == K_A);
    assert(!combos_has_active());

    /* Scoped slots ignore matching keycodes outside their active layer. */
    reset();
    vial_combos[0] = (vial_combo_entry_t){{0x04, 0x05}, 0x28};
    vial_storage.data.combo_scope_magic = VIAL_COMBO_SCOPE_MAGIC;
    vial_storage.data.combo_layers[0] = 2; /* layer 1 */
    assert(!combos_process_event(0, 0, true, g_mock_ticks));
    assert(!combos_process_event(0, 1, true, g_mock_ticks));
    assert(lookup_count == 0);
    active_layer = 1;
    assert(combos_process_event(0, 0, true, g_mock_ticks));
    assert(combos_process_event(0, 1, true, g_mock_ticks));
    assert(sent_down == 1 && last_sent_key == K_ENT);
    active_layer = 0;
    assert(combos_process_event(0, 0, false, g_mock_ticks));
    assert(combos_process_event(0, 1, false, g_mock_ticks));
    assert(sent_up == 1);

    /* A press buffered by a global combo on layer 0 cannot complete a layer 1 combo. */
    reset();
    vial_combos[0] = (vial_combo_entry_t){{0x04, 0x05}, 0x28};
    vial_combos[1] = (vial_combo_entry_t){{0x04, 0x06}, 0x28};
    vial_storage.data.combo_scope_magic = VIAL_COMBO_SCOPE_MAGIC;
    vial_storage.data.combo_layers[0] = 2;
    assert(combos_process_event(0, 0, true, g_mock_ticks));
    active_layer = 1;
    assert(combos_process_event(0, 1, true, g_mock_ticks));
    assert(sent_down == 0);

    /* Position combos survive remapping and ignore keys with the original keycode. */
    reset();
    vial_combos[0] = (vial_combo_entry_t){{vial_combo_matrix_key(0, 0), vial_combo_matrix_key(0, 1)}, 0x28};
    vial_storage.data.combo_scope_magic = VIAL_COMBO_SCOPE_MAGIC;
    vial_storage.data.combo_layers[0] = VIAL_COMBO_MATRIX | 3;
    assert(!combos_process_event(0, 0, true, g_mock_ticks)); /* wrong layer */
    active_layer = 2;
    assert(!combos_process_event(0, 3, true, g_mock_ticks)); /* sends A from a different position */
    assert(combos_process_event(0, 0, true, g_mock_ticks)); /* original A position now sends C */
    assert(combos_process_event(0, 1, true, g_mock_ticks));
    assert(sent_down == 1 && last_sent_key == K_ENT);

    printf("combos: bypass, combo fire/release, pending flush and term flush passed\n");
    return 0;
}
