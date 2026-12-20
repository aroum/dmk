import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class PointerTests(unittest.TestCase):
    def test_ps2_frames_motion_and_pad_gestures(self):
        here = Path(__file__).resolve().parent
        root = here.parents[1]
        platform = root / "keyboards/hhkb_studio/platform"
        for flags in ([], ["-DSTUDIO_JIS"]):
            with tempfile.TemporaryDirectory() as temp:
                executable = Path(temp) / "pointer"
                subprocess.run(
                    [os.environ.get("CC", "clang"), "-std=c11", "-Wall", "-Wextra", "-Werror", *flags,
                     "-I", platform, "-I", root / "tests/split_mocks",
                     "-I", root / "dmk_core/features",
                     "-I", root / "dmk_core/include",
                     here / "pointer.c", platform / "studio_pointer.c", "-o", executable],
                    check=True,
                )
                subprocess.run([executable], check=True)
