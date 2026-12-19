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

    def test_led_timer_scans_distinct_colors_and_stops_for_static_frames(self):
        platform = ROOT / 'keyboards/hhkb_studio/platform'
        driver = (platform / 'studio_led.c').read_text()
        # Replace the peripheral definitions and initialization. Exercise the
        # actual frame submission, scanning and shutdown code.
        source = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include "studio_led.h"

static struct { uint32_t BSRR; } gpio;
static struct { uint32_t CCR1, CCR2, CCR3, EGR, SR, DIER; } timer;
#define GPIOA (&gpio)
#define TIM1 (&timer)
#define LED_SELECT_MASK (0x0FUL << 4)
#define LED_RAIL (1UL << 14)
#define TIM_EGR_UG 1U
#define TIM_DIER_UIE 1U
static uint32_t primask;
static uint32_t __get_PRIMASK(void) { return primask; }
static void __disable_irq(void) { primask = 1; }
static void __set_PRIMASK(uint32_t value) { primask = value; }
''' + driver[driver.index('static uint32_t scan_colors'):] + r'''
int main(void) {
    const uint32_t different[] = {0xFF0000, 0, 0x0000FF, 0x008000};
    studio_led_set_frame(different);
    assert(TIM1->DIER == TIM_DIER_UIE && GPIOA->BSRR == LED_SELECT_MASK && !primask);

    TIM1_UP_TIM16_IRQHandler();
    assert(GPIOA->BSRR == (STUDIO_LED_3 << 20));
    assert(TIM1->CCR1 == 0 && TIM1->CCR2 == 0 && TIM1->CCR3 == 255);
    TIM1_UP_TIM16_IRQHandler();
    assert(GPIOA->BSRR == (STUDIO_LED_4 << 20));
    assert(TIM1->CCR1 == 0 && TIM1->CCR2 == 128 && TIM1->CCR3 == 0);
    TIM1_UP_TIM16_IRQHandler();
    assert(GPIOA->BSRR == (STUDIO_LED_1 << 20));
    assert(TIM1->CCR1 == 255 && TIM1->CCR2 == 0 && TIM1->CCR3 == 0);

    const uint32_t same[] = {0, 0xFFFF00, 0, 0xFFFF00};
    studio_led_set_frame(same);
    TIM1_UP_TIM16_IRQHandler(); // A pending interrupt must leave the static frame alone.
    assert(TIM1->DIER == 0 && GPIOA->BSRR == ((STUDIO_LED_2 | STUDIO_LED_4) << 20));
    assert(TIM1->CCR1 == 255 && TIM1->CCR2 == 255 && TIM1->CCR3 == 0);

    studio_led_set_frame(different);
    __disable_irq(); // STOP2 uses the direct off path with PRIMASK already set.
    studio_led_set(0, 0);
    assert(primask && TIM1->DIER == 0 && GPIOA->BSRR == (LED_RAIL << 16));
    assert(TIM1->CCR1 == 0 && TIM1->CCR2 == 0 && TIM1->CCR3 == 0);
}
'''
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / 'led.c'
            exe = Path(temp) / 'led'
            src.write_text(source)
            subprocess.run([os.environ.get('CC', 'clang'), '-std=c11', '-Wall', '-Wextra',
                            '-Werror', '-I', str(platform), str(src), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)
