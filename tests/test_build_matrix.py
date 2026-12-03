"""Exercise local matrix control flow without invoking the cross toolchains."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class BuildMatrixTest(unittest.TestCase):
    def test_all_targets_run_even_when_one_fails(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "tests").mkdir()
            matrix = root / "tests/test_build_matrix.sh"
            shutil.copy(ROOT / "tests/test_build_matrix.sh", matrix)
            builder = root / "build_all.sh"
            builder.write_text(
                '#!/bin/bash\nprintf "%s\\n" "$*" >> "$BUILD_LOG"\n'
                '[[ -z "$FAIL_MCU" || "$*" != *"--mcu $FAIL_MCU"* ]]\n'
            )
            builder.chmod(0o755)
            log = root / "build.log"
            for failed_mcu in ("", "rp2350"):
                with self.subTest(failed_mcu=failed_mcu):
                    log.write_text("")
                    result = subprocess.run(
                        ["bash", str(matrix)],
                        env=dict(os.environ, BUILD_LOG=str(log), FAIL_MCU=failed_mcu),
                        capture_output=True,
                        text=True,
                    )
                    self.assertEqual(result.returncode, bool(failed_mcu), result.stdout)
                    self.assertEqual(len(log.read_text().splitlines()), 5)
                    self.assertIn("Build Matrix Summary", result.stdout)
