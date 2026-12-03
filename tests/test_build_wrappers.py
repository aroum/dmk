"""Smoke-test the real Bash and PowerShell wrappers with a recording CMake shim."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
POWERSHELL = shutil.which("pwsh")


class BuildWrapperTest(unittest.TestCase):
    def setUp(self):
        workspace = tempfile.TemporaryDirectory(prefix="dmk wrappers ")
        self.addCleanup(workspace.cleanup)
        self.root = Path(workspace.name)
        for script in ("build_all.sh", "build_all.ps1"):
            shutil.copy(ROOT / script, self.root)
        for name in ("hhkb_pro", "hhkb_studio"):
            (self.root / "keyboards" / name).mkdir(parents=True)
        shutil.copy(ROOT / "keyboards/hhkb_pro/config.h", self.root / "keyboards/hhkb_pro")
        self.external = self.root / "external board"
        self.external.mkdir()
        (self.external / "config.h").write_text("#define DEFAULT_MCU rp2040\n")
        shim_dir = self.root / "bin"
        shim_dir.mkdir()
        shim = shim_dir / "cmake"
        shim.write_text(
            "#!/usr/bin/env python3\n"
            "import json, os, sys\n"
            "args = sys.argv[1:]\n"
            "with open(os.environ['CMAKE_TEST_LOG'], 'a') as f:\n"
            "    f.write(json.dumps(args) + '\\n')\n"
            "phase = 'build' if args[0] == '--build' else 'configure'\n"
            "sys.exit(23 if phase == os.environ.get('CMAKE_TEST_FAIL') else 0)\n"
        )
        shim.chmod(0o755)
        self.log = self.root / "cmake.jsonl"
        self.env = dict(os.environ, PATH=f"{shim_dir}{os.pathsep}{os.environ['PATH']}", CMAKE_TEST_LOG=str(self.log))

    def invoke(self, wrapper, args, fail=""):
        script = self.root / f"build_all.{wrapper}"
        command = ["bash", str(script)] if wrapper == "sh" else [POWERSHELL, "-NoProfile", "-NonInteractive", "-File", str(script)]
        self.log.write_text("")
        result = subprocess.run(
            [*command, *args], cwd=self.root, env=dict(self.env, CMAKE_TEST_FAIL=fail),
            capture_output=True, text=True, timeout=30,
        )
        return result, [json.loads(line) for line in self.log.read_text().splitlines()]

    def check_wrapper(self, wrapper, keyboard, mcu, define, modules, clean):
        # Build switches and arguments must survive shell tokenization.
        args = [keyboard, str(self.external), mcu, "rp2350", define, "LEFT,VIAL", modules, "one;two"]
        result, calls = self.invoke(wrapper, args)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(len(calls), 2)
        configure, build = calls
        for flag in (
            "-DKEYBOARD=external board", f"-DKEYBOARD_DIR={self.external}", "-DMCU=rp2350",
            "-DPICO_PLATFORM=rp2350", "-DDEFINE=LEFT,VIAL", "-DDMK_MODULES=one;two",
        ):
            self.assertIn(flag, configure)
        self.assertEqual(Path(configure[configure.index("-B") + 1]), self.root / "build")
        self.assertEqual(build[:2], ["--build", str(self.root / "build")])
        self.assertIn("dmk_external board_rp2350_left", result.stdout)

        result, calls = self.invoke(wrapper, [keyboard, "hhkb_pro", define, "HHKB_CLASSIC", clean])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(len(calls), 2)
        self.assertIn("-DKEYBOARD=hhkb_pro", calls[0])
        self.assertIn("-DMCU=stm32l072", calls[0])
        self.assertIn("-DDEFINE=HHKB_CLASSIC", calls[0])
        self.assertEqual(calls[1][:2], ["--build", str(self.root / "build/hhkb-pro-script")])
        self.assertIn("dmk_hhkb_pro_stm32l072", result.stdout)
        self.assertNotIn("dmk_hhkb_pro_stm32l072_hhkb_classic", result.stdout)

        result, calls = self.invoke(wrapper, [keyboard, "hhkb_pro"])
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("-DDEFINE=", calls[0])

        for phase, count in (("configure", 1), ("build", 2)):
            with self.subTest(phase=phase):
                result, calls = self.invoke(wrapper, args, fail=phase)
                self.assertEqual(result.returncode, 23, result.stdout + result.stderr)
                self.assertEqual(len(calls), count)

        result, calls = self.invoke(wrapper, [keyboard, "hhkb_studio"])
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("config.h", result.stderr)
        self.assertEqual(calls, [])

    def test_bash_wrapper(self):
        self.check_wrapper("sh", "-b", "--mcu", "-d", "-m", "-c")

    def test_powershell_wrapper(self):
        if not POWERSHELL:
            if os.environ.get("DMK_REQUIRE_POWERSHELL") == "1":
                self.fail("CI requires pwsh to run build_all.ps1 smoke tests")
            self.skipTest("pwsh is not installed")
        self.check_wrapper("ps1", "-Keyboard", "-Mcu", "-Define", "-Modules", "-Clean")
