"""Exercise Fn+Space with a VIA keymap saved before MIDI was enabled."""

from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


class MidiKeymapTest(unittest.TestCase):
    def test_saved_typing_layers_use_factory_midi_bindings(self):
        with tempfile.TemporaryDirectory() as tmp:
            harness = Path(tmp) / "keymap.c"
            harness.write_text(r"""
#include <assert.h>
#include "config.h"
#include "keys.h"
#include "layers.h"
#include "vial.h"

vial_storage_t vial_storage;

void macros_run_layer_triggers(uint8_t layer) { (void)layer; }
void hooks_dispatch_layer_change(uint8_t layer) { (void)layer; }

int main(void) {
    layers_init();
    dynamic_keymap[BASE][HHKB_SPACE_INDEX] = K_SPC;
    dynamic_keymap[BASE][29] = K_Q;
    dynamic_keymap[BASE_2][29] = K_A;
    dynamic_keymap[HHKB][HHKB_SPACE_INDEX] = K_TRNS;

    assert(layers_lookup_key_by_index(HHKB_SPACE_INDEX) == K_SPC);
    layers_on(HHKB);
    assert(layers_lookup_key_by_index(HHKB_SPACE_INDEX) == DF(BASE_2));
    layers_set_default(BASE_2);
    layers_off(HHKB);
    assert(layers_lookup_key_by_index(29) == MIDI_SUSTAIN);
    assert(dynamic_keymap[BASE_2][29] == K_A);

    dynamic_keymap[BASE_2][29] = MIDI_NOTE_C_3;
    assert(layers_lookup_key_by_index(29) == MIDI_NOTE_C_3);
    layers_on(HHKB_2);
    assert(layers_lookup_key_by_index(HHKB_SPACE_INDEX) == DF(BASE));
    layers_set_default(BASE);
    layers_off(HHKB_2);
    assert(layers_lookup_key_by_index(29) == K_Q);
}
""")
            for name, flags in (("ANSI", []), ("JIS", ["-DHHKB_JIS"])):
                with self.subTest(layout=name):
                    binary = Path(tmp) / name
                    subprocess.run([
                        "cc", "-std=gnu11", "-DHHKB_MIDI=1", "-DMIDI_USB", "-DDMK_KEYMAP_LOOKUP_OVERRIDE", *flags,
                        "-I", str(ROOT / "keyboards/hhkb_pro"),
                        "-I", str(ROOT / "keyboards/hhkb_pro/modules/stm32"),
                        "-I", str(ROOT / "dmk_core/include"),
                        "-I", str(ROOT / "dmk_core/features"),
                        "-I", str(ROOT / "dmk_core/drivers"),
                        "-I", str(ROOT / "tests/mocks"),
                        str(harness), str(ROOT / "dmk_core/features/layers.c"),
                        str(ROOT / "keyboards/hhkb_pro/modules/piezo/midi_keymap.c"),
                        "-o", str(binary),
                    ], check=True)
                    subprocess.run([str(binary)], check=True)
