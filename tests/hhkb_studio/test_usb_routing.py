"""Studio USB output transitions, using the production Studio USB driver."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
try:
    from .test_radio_routing import ROOT, function
except ImportError:
    from test_radio_routing import ROOT, function


class UsbRoutingTests(unittest.TestCase):
    def test_release_and_resync_without_cross_host_reports(self):
        source = (ROOT/'keyboards/hhkb_studio/platform/drivers/app_usb_tinyusb.c').read_text()
        signatures = ('void USB_HID_ResyncKeyboard(', 'static void usb_output_task(',
                      'static void usb_keyboard_flush(', 'static bool usb_enqueue_key_report(',
                      'bool USB_HID_SendReport(', 'bool USB_HID_SendConsumerReport(',
                      'bool USB_HID_SendMouseReport(')
        production = '\n'.join(function(source, sig) for sig in signatures)
        harness = (Path(__file__).parent/'usb_routing.c').read_text().replace('/* PRODUCTION */', production)
        with tempfile.TemporaryDirectory() as temp:
            src=Path(temp)/'usb.c';src.write_text(harness)
            exe=Path(temp)/'usb'
            subprocess.run([os.environ.get('CC','clang'),'-std=c11','-Wall','-Wextra','-Werror',
                            '-I',str(ROOT/'dmk_core/drivers'),str(src),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
