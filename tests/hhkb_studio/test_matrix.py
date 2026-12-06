import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class MatrixTests(unittest.TestCase):
    def test_ansi_scan_and_layer_lookup(self):
        self.check_layout()

    def test_jis_scan_and_layer_lookup(self):
        self.check_layout("-DSTUDIO_JIS")

    def check_layout(self, *defines):
        here = Path(__file__).resolve().parent
        root = here.parents[1]
        board = root / "keyboards/hhkb_studio"
        core = root / "dmk_core"
        with tempfile.TemporaryDirectory() as temp:
            executable = Path(temp) / "matrix"
            subprocess.run(
                [os.environ.get("CC", "clang"), "-std=c11", "-DNO_MACROS", "-DMATRIX_SCAN_IRQ", *defines,
                 "-I", board, "-I", board / "platform", "-I", root / "tests/split_mocks",
                 "-I", core / "include", "-I", core / "core", "-I", core / "features",
                 "-I", core / "drivers", "-I", core / "config",
                 here / "matrix.c", core / "drivers/matrix.c", core / "features/layers.c",
                 "-o", executable],
                check=True,
            )
            subprocess.run([executable], check=True)
