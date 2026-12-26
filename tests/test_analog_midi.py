import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class AnalogMidiTest(unittest.TestCase):
    def test_velocity_and_modwheel(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            harness = path / "test_analog_midi.c"
            harness.write_text('''
#include <assert.h>
#include "analog_midi.h"

int main(void) {
    analog_midi_cfg_t cfg;
    analog_midi_cfg_defaults(&cfg);

    // Fast press -> max_vel (127)
    analog_midi_key_t fast;
    analog_midi_key_reset(&fast);
    bool trig = false;
    analog_midi_update_velocity(&fast, &cfg, 120, 10, &trig);
    assert(!trig);
    uint8_t v_fast = analog_midi_update_velocity(&fast, &cfg, 520, 15, &trig);
    assert(trig && v_fast == 127);

    // Re-arm only after dropping below reset_pm
    analog_midi_update_velocity(&fast, &cfg, 400, 20, &trig);
    assert(!trig);
    analog_midi_update_velocity(&fast, &cfg, 50, 25, &trig);
    assert(!trig);

    // Slow press -> min_vel (20)
    analog_midi_update_velocity(&fast, &cfg, 110, 30, &trig);
    assert(!trig);
    uint8_t v_slow = analog_midi_update_velocity(&fast, &cfg, 510, 160, &trig);
    assert(trig && v_slow == 20);

    // Mod wheel from travel
    analog_midi_mod_t mod;
    analog_midi_mod_reset(&mod);
    uint8_t cc = 0;
    assert(analog_midi_update_modwheel(&mod, &cfg, 0, &cc) && cc == 0);
    assert(!analog_midi_update_modwheel(&mod, &cfg, 50, &cc));
    assert(analog_midi_update_modwheel(&mod, &cfg, 515, &cc) && cc == 64);
    assert(analog_midi_update_modwheel(&mod, &cfg, 950, &cc) && cc == 127);
    assert(!analog_midi_update_modwheel(&mod, &cfg, 1000, &cc));
    assert(analog_midi_update_modwheel(&mod, &cfg, 20, &cc) && cc == 0);
    return 0;
}
''')
            binary = path / "test_analog_midi"
            module = ROOT / "modules/analog/analog_midi"
            subprocess.run([
                "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                "-I", str(module), str(module / "analog_midi.c"), str(harness),
                "-o", str(binary),
            ], check=True)
            subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    unittest.main()
