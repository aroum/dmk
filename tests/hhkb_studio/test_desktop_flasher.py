from pathlib import Path
import sys
import unittest
from unittest.mock import Mock, patch

TOOLS = Path(__file__).resolve().parents[2] / "keyboards/hhkb_studio/tools"
sys.path.insert(0, str(TOOLS))
import hhkb_studio_flasher_desktop as flasher


class DesktopFlasherTest(unittest.TestCase):
    def test_bundled_prober_is_a_valid_main_image(self):
        self.assertTrue(flasher.load_prober())

    def test_bootloader_rejected_chunk_stops_before_reboot(self):
        image = flasher.load_prober()
        packets = list(flasher.firmup.packets(image))
        device = Mock()
        device.read.side_effect = [expected for _, expected in packets[:2]] + [b""]
        progress = Mock()
        with patch.object(flasher.firmup, "send") as send:
            with self.assertRaisesRegex(OSError, "Invalid or missing PFU reply"):
                flasher.transfer_with_progress(device, image, progress)
        self.assertEqual([call.args[1] for call in send.call_args_list],
                         [request for request, _ in packets[:3]])
        total_chunks = (len(image) + flasher.CHUNK_SIZE - 1) // flasher.CHUNK_SIZE
        progress.assert_called_once_with(1, total_chunks)
