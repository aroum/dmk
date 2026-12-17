"""Host model of STOP control flow; does not simulate STM32 low-power hardware."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class PowerTests(unittest.TestCase):
    def test_stop_resume_and_pending_interrupts(self):
        self.check()

    def test_stop_resume_at_80_mhz(self):
        self.check('-DSTUDIO_CLOCK_80MHZ')

    def test_bounded_diagnostic(self):
        self.check('-DSTUDIO_SLEEP_DIAGNOSTICS')

    def test_normal_build_cannot_request_stop(self):
        self.check(deep=False)

    def check(self, *flags, deep=True):
        root = Path(__file__).resolve().parents[2]
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            headers = {
                'FreeRTOS.h': '#include <stdint.h>\ntypedef uint32_t TickType_t;\n#define pdMS_TO_TICKS(x) (x)\n',
                'task.h': '#include "FreeRTOS.h"\nTickType_t xTaskGetTickCount(void);\n',
                'tusb.h': '#include <stdbool.h>\nbool tud_mounted(void); bool tud_suspended(void);\n',
                'hooks.h': '#define DMK_HOOK_SUBSCRIBER(name, ...) static const struct {bool (*matrix_change)(uint8_t,uint8_t,bool);} name = {__VA_ARGS__}\n',
                'vial.h': '#include <stdint.h>\nuint16_t vial_settings_value(uint8_t, uint16_t);\n',
            }
            for name, data in headers.items():
                (tmp / name).write_text(data)
            subprocess.run([os.environ.get('CC', 'clang'), '-std=c11', *(['-DSTUDIO_DEEP_SLEEP'] if deep else []), *flags,
                            '-I', tmp, '-I', root / 'tests/hhkb_studio/power_mocks',
                            root / 'tests/hhkb_studio/power.c', '-o', tmp / 'test'], check=True)
            subprocess.run([tmp / 'test'], check=True)
