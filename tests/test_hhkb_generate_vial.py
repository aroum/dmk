"""Keep HHKB's embedded geometry in sync with its curated VIA definition."""

import json
import lzma
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
GENERATOR = ROOT / "keyboards/hhkb_pro/tools/generate_vial.py"
VIA = ROOT / "keyboards/hhkb_pro/via.json"


class HhkbGenerateVialTest(unittest.TestCase):
    def generate(self, source, output):
        subprocess.run([sys.executable, str(GENERATOR), str(source), str(output)], check=True)
        return json.loads(output.read_text(encoding="utf-8"))

    def test_curated_layout_survives_generation_and_compression(self):
        source_bytes = VIA.read_bytes()
        via = json.loads(source_bytes)
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / "vial.json"
            vial = self.generate(VIA, output)
            self.assertEqual(vial["layouts"], via["layouts"])
            self.assertEqual(vial["matrix"], {"rows": 5, "cols": 15})
            self.assertEqual(vial["customKeycodes"], [])
            self.assertNotIn("menus", vial)
            self.assertEqual(vial, json.loads((ROOT / "keyboards/hhkb_pro/vial.json").read_bytes()))

            header = Path(tmp) / "vial_generated.h"
            subprocess.run([sys.executable, str(ROOT / "tools/vial/compress.py"),
                            str(output), str(header)], check=True, capture_output=True)
            array = header.read_text().split("vial_keyboard_def[] = {", 1)[1].split("};", 1)[0]
            compressed = bytes(int(b, 16) for b in re.findall(r"0x([0-9a-f]{2})", array))
            self.assertEqual(json.loads(lzma.decompress(compressed)), vial)
        self.assertEqual(VIA.read_bytes(), source_bytes)

    def test_override_definition_preserves_via_and_exposes_sixteen_rules(self):
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / "via.json"
            subprocess.run([sys.executable, str(GENERATOR), str(VIA), str(output), "--key-overrides"], check=True)
            via = json.loads(output.read_bytes())
        menu = via["menus"][0]["content"].pop()
        self.assertEqual(via, json.loads(VIA.read_bytes()))
        self.assertEqual(menu["label"], "Key Overrides")
        self.assertEqual(menu["showIf"], "{id_firmware_version} == 6 || {id_firmware_version} == 8")
        controls = menu["content"]
        self.assertEqual([c["content"][1:] for c in controls], [[0, i] for i in range(80, 144)])
        for rule in range(16):
            fields = controls[rule * 4:rule * 4 + 4]
            self.assertEqual([c["label"] for c in fields],
                             [f"Rule {rule + 1} · {label}" for label in ("Modifiers", "Layer", "Input", "Output")])
            self.assertNotIn("showIf", fields[0])
            for field in fields[1:]:
                self.assertEqual(field["showIf"], f"{{id_hhkb_override_{80 + 4 * rule}}} > 0")
        self.assertEqual(dict(controls[0]["options"])["Ctrl"], 1)
        self.assertEqual(dict(controls[0]["options"])["Disabled"], 0)
        self.assertEqual(dict(controls[1]["options"])["2"], 2)
        self.assertEqual(dict(controls[2]["options"])["B"], 5)
        self.assertEqual(dict(controls[3]["options"])["Arrow Left"], 80)
        self.assertEqual(dict(controls[3]["options"])["Backspace"], 42)

    def test_studio_overrides_preserve_existing_controls_and_addresses(self):
        studio_via = ROOT / "keyboards/hhkb_studio/via.json"
        with tempfile.TemporaryDirectory() as tmp:
            output = Path(tmp) / "via.json"
            subprocess.run([sys.executable, str(GENERATOR), str(studio_via), str(output),
                            "--key-overrides", "--studio"], check=True)
            via = json.loads(output.read_bytes())
        controls = via["menus"][0]["content"].pop()["content"]
        self.assertEqual(via, json.loads(studio_via.read_bytes()))
        self.assertEqual([control["content"][1:] for control in controls],
                         [[0, address] for address in range(144, 208)])

    def test_geometry_edits_propagate_without_changing_matrix_labels(self):
        via = json.loads(VIA.read_bytes())
        rows = via["layouts"]["keymap"]
        keys = [k for row in rows for k in row if isinstance(k, str)]
        jis = [k for k in keys if k.split("\n")[3] == "0,1"]
        self.assertEqual(len(jis), 69)
        self.assertEqual(len({k.split("\n")[0] for k in jis}), 69)
        # A future geometry edit must propagate without changing generator code.
        rows[-1][rows[-1].index("1,6\nSpace\n\n0,1") - 1]["w"] = 2.75
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "via.json"
            source.write_text(json.dumps(via), encoding="utf-8")
            vial = self.generate(source, Path(tmp) / "vial.json")
        self.assertEqual(vial["layouts"], via["layouts"])
        self.assertEqual([k for row in vial["layouts"]["keymap"] for k in row
                          if isinstance(k, str)], keys)

    def test_rejects_overwriting_via_source(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / "via.json"
            original = VIA.read_bytes()
            source.write_bytes(original)
            result = subprocess.run([sys.executable, str(GENERATOR), str(source), str(source)],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Input and output must differ", result.stderr)
            self.assertEqual(source.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
