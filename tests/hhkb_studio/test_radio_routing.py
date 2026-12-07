"""Run production Studio routing with simulated UART, power and RTOS queues."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]


def function(source, signature):
    start = source.index(signature)
    brace = source.index('{', start)
    depth = 1
    end = brace + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


class RoutingTests(unittest.TestCase):
    def test_studio_output_profiles_reconnect_and_passkey(self):
        self.run_routing(False)

    def test_read_only_radio_trace(self):
        self.run_routing(True)

    def run_routing(self, diagnostic):
        platform = ROOT / 'keyboards/hhkb_studio/platform'
        source = (platform / 'studio_radio.c').read_text()
        # Hardware/task-loop boundaries are replaced; all routing, profile,
        # FIFO, UART framing and status handlers below are production code.
        source = source[source.index('#define RADIO_COMMAND'):]
        for signature in ('void USART2_IRQHandler(', 'static void uart_write(',
                          'static void radio_task(', 'void studio_radio_start('):
            source = source.replace(function(source, signature), '')
        harness = (Path(__file__).parent / 'radio_routing.c').read_text()
        harness = harness.replace('/* PRODUCTION */', source)
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / 'routing.c'
            src.write_text(harness)
            exe = Path(temp) / 'routing'
            subprocess.run([os.environ.get('CC', 'clang'), '-std=c11', '-Wall', '-Wextra',
                            '-Werror', '-Wno-unused-function', '-Wno-unused-variable',
                            *(['-DSTUDIO_RADIO_DIAGNOSTICS=1'] if diagnostic else []),
                            '-I', str(platform), str(src), str(platform / 'studio_radio_protocol.c'),
                            '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
