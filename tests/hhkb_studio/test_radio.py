import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class RadioTests(unittest.TestCase):
    def test_radio_parser_and_battery_conversion(self):
        here = Path(__file__).resolve().parent
        platform = here.parents[1] / "keyboards/hhkb_studio/platform"
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "radio"
            subprocess.run(
                [os.environ.get("CC", "clang"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-I", platform, here / "radio.c", platform / "studio_radio_protocol.c",
                 "-o", executable],
                check=True,
            )
            subprocess.run([executable], check=True)
