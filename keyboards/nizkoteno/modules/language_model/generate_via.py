"""Add language model controls to the ordinary Nizkoteno VIA definition."""

import json
import sys
from pathlib import Path

source, destination = map(Path, sys.argv[1:3])
definition = json.loads(source.read_text())
if sys.argv[3:] == ["--t8"]:
    definition["name"] = "Nizkoteno T8"
    definition["productId"] = "0x4022"
    destination.write_text(json.dumps(definition, indent=2, ensure_ascii=False) + "\n")
    sys.exit()

definition["name"] = "Nizkoteno (Russian Language Model)"
definition["productId"] = "0x4021"
definition["menus"].append(
    {
        "label": "Language Model",
        "content": [
            {
                "label": "Russian",
                "content": [
                    {
                        "label": "Russian autocomplete on Tab",
                        "type": "toggle",
                        "content": ["id_nizkoteno_autocomplete", 4, 1],
                    },
                    {
                        "label": "Russian typo correction on Space",
                        "type": "toggle",
                        "content": ["id_nizkoteno_typo_correction", 4, 2],
                    },
                    {
                        "label": "Log model and HID timing to Console",
                        "type": "toggle",
                        "content": ["id_nizkoteno_model_timing", 4, 3],
                    },
                ],
            }
        ],
    }
)
destination.write_text(json.dumps(definition, indent=2, ensure_ascii=False) + "\n")
