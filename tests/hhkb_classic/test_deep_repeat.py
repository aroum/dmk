"""Exercise the HHKB Pro repeat scheduler and its HID report updates."""
from pathlib import Path
import subprocess
import tempfile
import unittest

from .test_hybrid_button import ROOT, function


class DeepRepeatTest(unittest.TestCase):
    def test_settings_depth_and_independent_repeat_timing(self):
        module = ROOT / "modules/analog/deep_repeat"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            (path / "config.h").write_text("#define MATRIX_ROWS 5\n#define MATRIX_COLS 15\n")
            (path / "FreeRTOS.h").write_text(
                "#include <stdint.h>\ntypedef uint32_t TickType_t;\n"
                "#define configTICK_RATE_HZ 1000U\n#define pdMS_TO_TICKS(ms) (ms)\n"
                "#define portMAX_DELAY UINT32_MAX\n"
            )
            harness = path / "repeat.c"
            harness.write_text(r'''
#include <assert.h>
#include "deep_repeat.h"
#include "keys.h"

static unsigned repeats, count, changes;
static uint8_t last[8];

void hhkb_settings_mark_dirty(void) { ++changes; }

void usb_repeat_keys(const uint8_t *keys, unsigned n) {
    ++repeats;
    count = n;
    for (unsigned i = 0; i < n; ++i)
        last[i] = keys[i];
}

int main(void) {
    uint8_t value;
    hhkb_repeat_load(0);
    assert(hhkb_repeat_save() == 0);
    assert(hhkb_repeat_via(8, 73, 0, &value) && value == 0);
    assert(hhkb_repeat_via(8, 77, 0, &value) && value == 85);
    assert(hhkb_repeat_via(8, 78, 0, &value) && value == 40);
    assert(!hhkb_repeat_via(7, 77, 101, &value) && changes == 0);
    assert(hhkb_repeat_via(7, 77, 100, &value));
    assert(hhkb_repeat_via(7, 73, 1, &value));
    assert(hhkb_repeat_via(7, 78, 50, &value));
    assert(hhkb_repeat_via(7, 76, 0, &value));
    hhkb_repeat_load(hhkb_repeat_save());
    assert(hhkb_repeat_via(8, 78, 0, &value) && value == 50);
    assert(hhkb_repeat_via(8, 77, 0, &value) && value == 100);

    hhkb_repeat_key(0, 0, HID_KEY_ARROW_LEFT, true);
    hhkb_repeat_key(0, 1, HID_KEY_PAGE_DOWN, true);
    hhkb_repeat_key(0, 2, HID_KEY_BACKSPACE, true);
    hhkb_repeat_depth[0][2] = 2;
    hhkb_repeat_tick(0);
    hhkb_repeat_tick(250);
    assert(repeats == 0);

    // A short deep press sends no repeat after the key is released.
    hhkb_repeat_depth[0][0] = 2;
    hhkb_repeat_tick(250);
    hhkb_repeat_key(0, 0, HID_KEY_ARROW_LEFT, false);
    hhkb_repeat_tick(500);
    assert(repeats == 0);

    hhkb_repeat_key(0, 0, HID_KEY_ARROW_LEFT, true);
    hhkb_repeat_tick(600);
    hhkb_repeat_depth[0][1] = 2;
    hhkb_repeat_tick(605);
    hhkb_repeat_tick(849);
    assert(repeats == 0);
    hhkb_repeat_tick(850);
    assert(repeats == 1 && count == 1 && last[0] == HID_KEY_ARROW_LEFT);
    hhkb_repeat_tick(855);
    assert(repeats == 2 && count == 1 && last[0] == HID_KEY_PAGE_DOWN);
    hhkb_repeat_key(0, 1, HID_KEY_PAGE_DOWN, false);
    hhkb_repeat_depth[0][0] = 1; // Stay in deep repeat within the hysteresis band.
    hhkb_repeat_tick(869);
    assert(repeats == 2);
    hhkb_repeat_tick(870);
    assert(repeats == 3 && last[0] == HID_KEY_ARROW_LEFT);

    // Leaving the deep zone resets the delay even without releasing the key.
    hhkb_repeat_depth[0][0] = 0;
    hhkb_repeat_tick(880);
    hhkb_repeat_depth[0][0] = 2;
    hhkb_repeat_tick(UINT32_MAX - 10);
    hhkb_repeat_tick(238);
    assert(repeats == 3);
    hhkb_repeat_tick(239);
    assert(repeats == 4 && last[0] == HID_KEY_ARROW_LEFT);
    hhkb_repeat_key(0, 0, HID_KEY_ARROW_LEFT, false);
    hhkb_repeat_key(0, 2, HID_KEY_BACKSPACE, false);
    assert(hhkb_repeat_tick(259) == portMAX_DELAY && repeats == 4);
}
''')
            binary = path / "repeat"
            subprocess.run([
                "cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DHHKB_DEEP_REPEAT=1",
                "-I", str(path), "-I", str(module), "-I", str(ROOT / "dmk_core/include"),
                "-I", str(ROOT / "dmk_core/drivers"),
                "-I", str(ROOT / "modules/analog/rapid_trigger"), "-I", str(ROOT / "keyboards/hhkb_pro/modules/ec"), str(module / "deep_repeat.c"), str(harness),
                "-o", str(binary),
            ], check=True)
            subprocess.run([str(binary)], check=True)

    def test_repeat_reports_preserve_modifier_and_other_keys(self):
        source = (ROOT / "dmk_core/drivers/usb.c").read_text()
        harness = r'''
#include <assert.h>
#include "app_usb_hid.h"
#include "keys.h"
#define KEY_REPORT_SIZE 6
static USB_HID_KeyboardReport_TypeDef current_report = {1, 2, 0,
    {HID_KEY_ARROW_LEFT, HID_KEY_ARROW_RIGHT, HID_KEY_BACKSPACE}};
static uint8_t s_key_refs[6] = {1, 2, 1};
static unsigned sent;

static void USB_HID_SendRepeat(const USB_HID_KeyboardReport_TypeDef *released,
                               const USB_HID_KeyboardReport_TypeDef *pressed) {
    ++sent;
    assert(released->Modifier == 2 && pressed->Modifier == 2);
    assert(released->Keycodes[0] == 0 && pressed->Keycodes[0] == HID_KEY_ARROW_LEFT);
    assert(released->Keycodes[1] == HID_KEY_ARROW_RIGHT);
    assert(released->Keycodes[2] == HID_KEY_BACKSPACE);
}
'''
        harness += function(source, "void usb_repeat_keys(")
        harness += r'''
int main(void) {
    const uint8_t keys[] = {HID_KEY_ARROW_LEFT, HID_KEY_ARROW_RIGHT};
    usb_repeat_keys(keys, 2);
    assert(sent == 1 && s_key_refs[0] == 1 && s_key_refs[1] == 2);
    assert(current_report.Keycodes[0] == HID_KEY_ARROW_LEFT);
    usb_repeat_keys(keys + 1, 1);
    assert(sent == 1);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)
            source_file = path / "repeat_report.c"
            source_file.write_text(harness)
            binary = path / "repeat_report"
            subprocess.run([
                "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                "-I", str(ROOT / "dmk_core/drivers"), "-I", str(ROOT / "dmk_core/include"),
                str(source_file), "-o", str(binary),
            ], check=True)
            subprocess.run([str(binary)], check=True)
