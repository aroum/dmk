"""Exercise the Studio VIA behavior handlers against simulated flash and radio."""
import json
from pathlib import Path
import subprocess
import tempfile
import unittest

try:
    from .test_radio_routing import ROOT
except ImportError:
    from test_radio_routing import ROOT


class StudioBehaviorTests(unittest.TestCase):
    def test_via_controls_share_vial_hold_tap_slots(self):
        studio = ROOT / "keyboards/hhkb_studio"
        platform = studio / "platform"
        source = (platform / "studio_vial_storage.c").read_text()
        enums = source[source.index("enum {"):source.index("// Pointer/scroll speeds")]
        handlers = source[source.index("static bool update_setting("):
                          source.index("bool vial_platform_storage_load(")]
        harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "studio_behavior.h"

typedef uint32_t TickType_t;
#define configTICK_RATE_HZ 1000U
#define DMK_FW_VERSION "test-version"
#define STUDIO_SETTINGS_MAGIC UINT32_C(0x51534D31)
#define SOCD_VIA_FIRST 68
#define VIAL_QS_TAPPING_TERM 7
#define VIAL_QS_PERMISSIVE_HOLD 22
#define VIAL_QS_QUICK_TAP_TERM 25
#define TAPPING_TERM_DEFAULT 200
#define DMK_PERMISSIVE_HOLD_ENABLED 0
#define QUICK_TAP_TERM 0
#define dmk_snprintf snprintf

static struct {
    struct { uint32_t settings_magic; uint16_t settings[49]; } data;
} vial_storage;
static unsigned saves;
static bool pairing;
static uint8_t profile;
static TickType_t ticks;
static uint16_t socd_config;

static void vial_eeprom_save(void) { ++saves; }
static uint16_t vial_settings_value(uint8_t id, uint16_t fallback) {
    uint16_t value = vial_storage.data.settings[id];
    return vial_storage.data.settings_magic == STUDIO_SETTINGS_MAGIC && value ? value - 1 : fallback;
}
static TickType_t xTaskGetTickCount(void) { return ticks; }
static bool studio_radio_usb_enabled(void) { return !profile; }
static uint8_t studio_radio_selected_profile(void) { return profile; }
static uint8_t studio_radio_connected_profile(void) { return profile; }
static bool studio_radio_profile_action(uint8_t slot, bool pair) {
    if (slot > 4) return false;
    profile = slot;
    pairing = pair;
    return true;
}
static bool socd_via(uint8_t op, uint8_t id, uint8_t value, uint8_t *reply) {
    assert(id == SOCD_VIA_FIRST);
    if (op == 8) *reply = socd_config;
    else if (value <= 1) socd_config = value;
    else return false;
    return true;
}
''' + enums + handlers + r'''
static uint8_t response[32];
static bool transfer(uint8_t op, uint8_t id, uint8_t value, uint8_t extra) {
    const uint8_t request[32] = {op, 0, id, value, extra};
    memset(response, 0, sizeof(response));
    return studio_behavior_via(request, response);
}

int main(void) {
    assert(hold_tap_config_value(0) == 200);
    assert(transfer(7, STUDIO_VIA_TAPPING_TERM, 1, 44)); // 300 ms, big endian.
    assert(hold_tap_config_value(0) == 300);
    assert(vial_storage.data.settings[VIAL_QS_TAPPING_TERM] == 301);
    assert(transfer(7, STUDIO_VIA_TAPPING_TERM, 1, 44) && saves == 1);
    assert(!transfer(7, STUDIO_VIA_TAPPING_TERM, 0, 0));
    vial_storage.data.settings[VIAL_QS_TAPPING_TERM] = 401;
    assert(transfer(8, STUDIO_VIA_TAPPING_TERM, 0, 0));
    assert(response[3] == 1 && response[4] == 144);
    assert(transfer(7, STUDIO_VIA_PERMISSIVE_HOLD, 1, 0) && hold_tap_config_value(1) == 1);
    assert(transfer(7, STUDIO_VIA_TAP_PREFERRED, 1, 0) && hold_tap_config_value(2) == 1);
    assert(transfer(7, STUDIO_VIA_QUICK_TAP, 0, 90) && hold_tap_config_value(3) == 90);

    assert(transfer(7, STUDIO_VIA_GESC_ALT, 1, 0));
    assert(transfer(7, STUDIO_VIA_GESC_GUI, 1, 0));
    assert(transfer(7, STUDIO_VIA_GESC_ALT, 0, 0) && studio_gesc_overrides() == 4);
    assert(transfer(7, STUDIO_VIA_GESC_IGNORE, 3, 0) && studio_gesc_ignore() == 3);
    assert(transfer(7, STUDIO_VIA_LED_MODE, STUDIO_LED_MODE_BLE, 0));
    assert(studio_indicator_mode() == STUDIO_LED_MODE_BLE);
    assert(transfer(8, STUDIO_VIA_LED_CUSTOM_COLOR, 0, 0) && response[3] == 0);
    assert(transfer(8, STUDIO_VIA_LED_COLOR, 0, 0) && response[3] == 0 && response[4] == 255);
    const unsigned saves_before_color = saves;
    assert(transfer(7, STUDIO_VIA_LED_COLOR, 255, 255) && saves == saves_before_color + 1);
    assert(transfer(7, STUDIO_VIA_LED_COLOR, 255, 255) && saves == saves_before_color + 1);
    assert(transfer(7, STUDIO_VIA_LED_CUSTOM_COLOR, 1, 0));
    assert(transfer(8, STUDIO_VIA_LED_CUSTOM_COLOR, 0, 0) && response[3] == 1);
    assert(!transfer(7, STUDIO_VIA_LED_CUSTOM_COLOR, 2, 0));
    assert(transfer(7, STUDIO_VIA_LED_CUSTOM_COLOR, 0, 0));
    assert(transfer(8, STUDIO_VIA_LED_COLOR, 0, 0) && response[3] == 255 && response[4] == 255);

    const uint8_t events[] = {STUDIO_LED_EVENT_CAPS, STUDIO_LED_EVENT_LAYER,
                              STUDIO_LED_EVENT_DEFAULT_2, STUDIO_LED_EVENT_HEARTBEAT};
    for (unsigned led = 0; led < 4; ++led) {
        const uint8_t id = STUDIO_VIA_LED_FIRST + led * 2;
        assert(transfer(8, id, 0, 0) && response[3] == STUDIO_LED_EVENT_AUTO);
        assert(transfer(7, id, events[led], 0));
        assert(transfer(7, id + 1, led * 31U, 255 - led));
        assert(!transfer(7, id, 5, 0));
    }
    for (unsigned led = 0; led < 4; ++led) {
        const uint8_t id = STUDIO_VIA_LED_FIRST + led * 2;
        assert(transfer(8, id, 0, 0) && response[3] == events[led]);
        assert(transfer(8, id + 1, 0, 0));
        assert(response[3] == led * 31U && response[4] == 255 - led);
    }

    assert(transfer(7, STUDIO_VIA_BT_PAIR, 2, 0) && pairing && profile == 2);
    assert(transfer(7, STUDIO_VIA_BT_PAIR, 0, 0) && profile == 2);
    assert(!transfer(7, STUDIO_VIA_BT_PROFILE, 5, 0));
    assert(transfer(8, STUDIO_VIA_BT_STATUS, 0, 0));
    assert(!strcmp((char *)&response[3], "BLE profile 2 connected"));
    assert(!transfer(7, STUDIO_VIA_FIRMWARE_VERSION, 1, 0));

    for (ticks = 0; ticks <= 1000; ++ticks) dmk_matrix_scan_observed();
    assert(transfer(8, STUDIO_VIA_MATRIX_RATE, 0, 0));
    assert(!strcmp((char *)&response[3], "1000 scans/s"));
    ticks = 2100;
    assert(transfer(8, STUDIO_VIA_MATRIX_RATE, 0, 0));
    assert(!strcmp((char *)&response[3], "0 scans/s"));

    assert(transfer(7, STUDIO_VIA_SOCD_FIRST, 1, 0));
    assert(vial_settings_value(STUDIO_SOCD_SETTING, 0) == 1);
    assert(!transfer(7, STUDIO_VIA_SOCD_FIRST, 2, 0));
    assert(vial_settings_value(STUDIO_SOCD_SETTING, 0) == 1);
}
'''
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            src = path / "behavior.c"
            exe = path / "behavior"
            src.write_text(harness)
            subprocess.run(["clang", "-std=c11", "-Wall", "-Wextra", "-Werror",
                            "-I", str(platform), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_via_behavior_addresses_are_unique(self):
        path = ROOT / "keyboards/hhkb_studio/via.json"
        groups = json.loads(path.read_text())["menus"][0]["content"]
        self.assertEqual([group["label"] for group in groups],
                         ["Hold-Tap", "Grave Escape", "Language Model", "Pointing Stick", "Gesture Pads", "LED",
                          "Power & Sleep", "Bluetooth", "SOCD", "Debug", "Reset & Recovery"])
        addresses = [tuple(control["content"][1:]) for group in groups for control in group["content"]]
        self.assertEqual(len(addresses), len(set(addresses)))
        self.assertTrue({(0, index) for index in range(87, 108) if index != 96}.issubset(addresses))
        self.assertTrue({(0, index) for index in range(110, 119)}.issubset(addresses))
        leds = next(group["content"] for group in groups if group["label"] == "LED")
        for control in leds[::2]:
            self.assertEqual([option[0] for option in control["options"]],
                             ["Automatic", "Off", "Debug heartbeat", "Caps Lock",
                              "Non-base layers", "Default layer 2"])


    def test_shared_definition_has_disjoint_layout_variants(self):
        studio = ROOT / "keyboards/hhkb_studio"
        via = json.loads((studio / "via.json").read_text())
        self.assertEqual(via["productId"], "0x4015")
        self.assertFalse((studio / "vial.json").exists())
        self.assertEqual(via["layouts"]["labels"], [["Layout", "ANSI", "JIS"]])
        variants = {"0,0": [], "0,1": []}
        for row in via["layouts"]["keymap"]:
            for entry in row:
                if isinstance(entry, str):
                    position, _, _, option = entry.split("\n")
                    variants[option].append(position)
        for keys in variants.values():
            self.assertEqual(len(keys), len(set(keys)))
        self.assertNotIn("4,0", variants["0,0"])
        self.assertIn("4,0", variants["0,1"])
        self.assertIn("2,14", variants["0,1"])  # JIS Enter
        self.assertIn("4,13", variants["0,1"])  # JIS Right
        jis = {entry.split("\n")[0]: entry.split("\n")[1]
               for row in via["layouts"]["keymap"] for entry in row
               if isinstance(entry, str) and entry.endswith("\n0,1")}
        self.assertEqual([jis[f"5,{i}"] for i in range(4)], ["BLL", "BLR", "BRL", "BRR"])
        self.assertEqual([jis[f"4,{i}"] for i in range(10, 14)], ["Fn", "←", "↓", "→"])
