#!/usr/bin/env python3
"""Generate the embedded HHKB Vial definition from the curated VIA layout."""

import argparse
import json
import re
from pathlib import Path


def make_vial_definition(via, include_controls=False):
    # Keep the physical layout verbatim: config.h has matrix coordinates but
    # cannot describe key widths, row offsets or the stepped JIS Enter key.
    definition = {
        "name": via["name"],
        "vendorId": via["vendorId"],
        "productId": via["productId"],
        "customKeycodes": [],
        "matrix": via["matrix"],
        "layouts": via["layouts"],
    }
    if include_controls:
        definition["customKeycodes"] = via.get("customKeycodes", [])
        definition["menus"] = via.get("menus", [])
    return definition


def add_key_overrides(via, first_address=80, keyboard="hhkb_pro"):
    # Use the firmware's HID names for both selectors. VIA and DIA exchange one byte per field.
    keys = Path(__file__).resolve().parents[3] / "dmk_core/include/keys.h"
    usages = [["None", 0]]
    for name, code in re.findall(r"^#define HID_KEY_(\w+) (0x[0-9A-Fa-f]+)", keys.read_text(), re.M):
        value = int(code, 16)
        if 4 <= value <= 0xA4:
            label = name.replace("_", " ")
            usages.append([label if len(label) == 1 else label.title(), value])

    modifiers = [["Disabled", 0]]
    names = ("Ctrl", "Shift", "Alt", "GUI")
    for mask in range(1, 16):
        modifiers.append(["+".join(name for bit, name in enumerate(names) if mask & (1 << bit)), mask])
    layers = [[str(layer), layer] for layer in range(4)]
    fields = [("Modifiers", modifiers), ("Layer", layers), ("Input", usages), ("Output", usages)]
    config = Path(__file__).resolve().parents[2] / keyboard / "config.h"
    count = int(re.search(r"^#define HHKB_KEY_OVERRIDE_COUNT (\d+)", config.read_text(), re.M).group(1))
    if not 1 <= count <= (256 - first_address) // 4:
        raise ValueError("Key override controls exceed the VIA address range")
    controls = []
    for rule in range(count):
        first_id = first_address + 4 * rule
        for index, (label, options) in enumerate(fields):
            address = first_id + index
            control = {"label": f"Rule {rule + 1} · {label}", "type": "dropdown", "options": options,
                       "content": [f"id_hhkb_override_{address}", 0, address]}
            if index:
                control["showIf"] = f"{{id_hhkb_override_{first_id}}} > 0"
            controls.append(control)
    menu = {"label": "Key Overrides", "content": controls}
    if keyboard == "hhkb_pro":
        menu["showIf"] = "{id_firmware_version} == 6 || {id_firmware_version} == 8"
    via["menus"][0]["content"].append(menu)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input_file", type=Path, help="Curated HHKB via.json")
    parser.add_argument("output_file", type=Path, help="Output definition (vial.json for firmware or via.json for VIA/DIA)")
    parser.add_argument("--include-controls", action="store_true",
                        help="Keep VIA menus and custom keycodes for DIA")
    parser.add_argument("--key-overrides", action="store_true",
                        help="Generate the full VIA/DIA definition for HHKB_KEY_OVERRIDES")
    parser.add_argument("--studio", action="store_true", help="Use Studio key override addresses")
    args = parser.parse_args()
    if args.input_file.resolve() == args.output_file.resolve():
        parser.error("Input and output must differ; preserve the full VIA definition")

    via = json.loads(args.input_file.read_text(encoding="utf-8"))
    if args.key_overrides:
        if args.studio:
            add_key_overrides(via, first_address=144, keyboard="hhkb_studio")
        else:
            add_key_overrides(via)
    else:
        via = make_vial_definition(via, include_controls=args.include_controls)
    args.output_file.parent.mkdir(parents=True, exist_ok=True)
    args.output_file.write_text(
        json.dumps(via, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )


if __name__ == "__main__":
    main()
