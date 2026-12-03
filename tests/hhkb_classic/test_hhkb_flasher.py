"""Offline tests for HHKB firmware validation; no device is written."""
import importlib.util
from pathlib import Path
import sys
import types
import unittest
from unittest.mock import patch
import tempfile

sys.modules.setdefault('hid', types.ModuleType('hid'))
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'keyboards/hhkb_pro/tools'))
spec = importlib.util.spec_from_file_location('hhkb_flasher', Path(__file__).resolve().parents[2] / 'keyboards/hhkb_pro/tools/hhkb_flasher.py')
flasher = importlib.util.module_from_spec(spec)
spec.loader.exec_module(flasher)

class FlasherValidationTest(unittest.TestCase):
    def test_find_vendor_interface_without_usage_metadata(self):
        devices = [
            {'path': f'1-11:1.{i}'.encode(), 'product_id': 0x20,
             'usage_page': 0, 'usage': 0, 'interface_number': i}
            for i in range(3)
        ]
        with patch.object(flasher.hid, 'enumerate', return_value=devices, create=True):
            self.assertEqual(flasher.find_hhkb_device()['interface_number'], 2)

    def setUp(self):
        self.good = flasher.wrap_binary_to_hfb(b'\x00\x50\x00\x20\x01\x00\x01\x08')

    def test_complete_model_families_and_suffixes(self):
        from .hhkb_model_cases import model_cases
        for number, expected in model_cases().items():
            with self.subTest(number=number):
                self.assertEqual(flasher.device_model(number), expected)
                self.assertEqual(flasher.device_model('  '+number.lower()+'  '), expected)

    def test_models(self):
        # Classic models (AHHX01)
        for model in ('PD-KB401W', 'PD-KB401B', 'PD-KB401WN', 'PD-KB401BN'):
            self.assertEqual(flasher.device_model(model), 'AHHX01')
        # Type-S models (AHHS01)
        for model in ('PD-KB401WSC', 'PD-KB401BSC', 'PD-KB401YSC'):
            self.assertEqual(flasher.device_model(model), 'AHHS01')
        # JIS models (PD-KB421)
        for model in ('PD-KB421BSC', 'PD-KB421WSC', 'PD-KB421YSC'):
            self.assertEqual(flasher.device_model(model), 'AHKS01')
        self.assertEqual(flasher.device_model('PD-KB800WSC1'), 'AHUX01')
        self.assertEqual(flasher.device_model('PD-KB820YNS'), 'AHJX01')
        self.assertIsNone(flasher.device_model('unknown'))
        self.assertEqual(flasher.validate_container(self.good, 'AHHX01'), 'AHHX01')
        with self.assertRaises(ValueError): flasher.validate_container(self.good, 'AHHS01')
        with self.assertRaises(ValueError): flasher.validate_container(self.good, None)
        with self.assertRaisesRegex(ValueError, 'does not match'): flasher.validate_container(self.good, 'AHKS01')
        self.assertEqual(flasher.validate_container(self.good, None, check_model=False), 'AHHX01')

    def test_crc_checks_independent_of_model(self):
        bad = bytearray(self.good)
        bad[10] ^= 1
        with self.assertRaisesRegex(ValueError, 'outer CRC'):
            flasher.validate_container(bad, 'AHHX01', check_model=False)
        outer = flasher.compute_crc16_mcrf4xx(bad[2:])
        bad[:2] = outer.to_bytes(2, 'little')
        with self.assertRaisesRegex(ValueError, 'firmware CRC'):
            flasher.validate_container(bad, 'AHHX01')
        self.assertEqual(flasher.validate_container(bad, 'AHHX01', check_crc=False), 'AHHX01')
        with self.assertRaises(ValueError): flasher.validate_container(bad, 'AHHS01', check_crc=False)

    def test_short_write_is_failure(self):
        dev = flasher.HHKBDevice.__new__(flasher.HHKBDevice)
        dev.handle = types.SimpleNamespace(write=lambda _: 2)
        with self.assertRaises(IOError): dev.send_report(b'hello')

    def test_reconnect_reopens_hid_after_mode_switch(self):
        old_handle = types.SimpleNamespace(close=lambda: None)
        new_handle = types.SimpleNamespace(open_path=lambda path: None,
                                           set_nonblocking=lambda value: None)
        dev = flasher.HHKBDevice.__new__(flasher.HHKBDevice)
        dev.dev_info = {'product_id': 32, 'path': b'old'}
        dev.handle = old_handle
        events = []
        def find_after_reset(product_id):
            events.append('enumerate')
            return {'product_id': product_id, 'path': b'old'}

        with patch.object(flasher.time, 'sleep', side_effect=events.append), \
             patch.object(flasher, 'find_hhkb_device', side_effect=find_after_reset), \
             patch.object(flasher.hid, 'device', return_value=new_handle, create=True):
            dev.reconnect()
        self.assertEqual(events, [10, 'enumerate'])
        self.assertIs(dev.handle, new_handle)
        self.assertEqual(dev.dev_info['path'], b'old')

    def test_reconnect_from_dmk_channel_looks_for_bank1_only(self):
        old_handle = types.SimpleNamespace(close=lambda: None)
        new_handle = types.SimpleNamespace(open_path=lambda path: None,
                                           set_nonblocking=lambda value: None)
        dev = flasher.HHKBDevice.__new__(flasher.HHKBDevice)
        dev.dev_info = {'vendor_id': flasher.DMK_VID, 'product_id': flasher.DMK_PID, 'path': b'dmk'}
        dev.handle = old_handle
        calls = []
        def find_after_reset(product_id, include_dmk=True):
            calls.append((product_id, include_dmk))
            return {'vendor_id': flasher.PFU_VID, 'product_id': 0x22, 'path': b'bank1'}

        with patch.object(flasher.time, 'sleep'), \
             patch.object(flasher, 'find_hhkb_device', side_effect=find_after_reset), \
             patch.object(flasher.hid, 'device', return_value=new_handle, create=True):
            dev.reconnect()
        self.assertEqual(calls, [(None, False)])  # any PFU product id, never DMK's own interface again
        self.assertEqual(dev.dev_info['path'], b'bank1')

    def test_find_includes_dmk_pfu_channel(self):
        dmk = {'vendor_id': flasher.DMK_VID, 'product_id': flasher.DMK_PID, 'usage_page': 0xFF00, 'usage': 1,
               'interface_number': 3, 'path': b'dmk'}
        via = dict(dmk, usage_page=0xFF60, usage=0x61, path=b'via')
        def enumerate_(vid=0, pid=0):
            return [] if vid == flasher.PFU_VID else [via, dmk]
        with patch.object(flasher.hid, 'enumerate', side_effect=enumerate_, create=True):
            self.assertEqual(flasher.find_hhkb_device()['path'], b'dmk')
            self.assertIsNone(flasher.find_hhkb_device(None, include_dmk=False))

    def test_firmware_transfer_matches_pfu_packet_format(self):
        image = flasher.wrap_binary_to_hfb(bytes(range(256)) * 256)
        dev = flasher.HHKBDevice.__new__(flasher.HHKBDevice)
        packets = []
        dev.send_report = packets.append
        dev.reconnect = lambda: None
        dev.read_report = lambda timeout_ms: b'\x55\x55' + packets[-1][2:3] + b'\x00\x00\x02'
        with patch.object(flasher.time, 'sleep'):
            self.assertTrue(dev.flash_firmware(image))
        self.assertEqual(packets[0][2], flasher.CMD_FIRMUP_MODE)
        self.assertEqual(packets[1][2], flasher.CMD_FIRMUP_START)
        self.assertEqual(packets[1][5:9], len(image).to_bytes(4, 'little'))
        self.assertEqual(packets[1][9:11], image[:2])
        chunks = packets[2:-1]
        self.assertEqual(b''.join(packet[7:] for packet in chunks), image[2:])
        self.assertTrue(all(len(packet) <= 64 for packet in chunks))
        self.assertTrue(all(packet[4] == len(packet) - 5 for packet in chunks))
        self.assertEqual(packets[-1][2], flasher.CMD_FIRMUP_END)

    def test_hybrid_transfer_and_nordic_error_reporting(self):
        from patch_hybrid_hfb import make_stm32_only

        image = make_stm32_only(b'\x00\x50\x00\x20\x09\x00\x01\x08' + bytes(4), layout='jis')
        self.assertEqual(flasher.validate_container(image, 'AHJX01'), 'AHJX01')
        for model in ('AHUX01', 'AHHS01', None):
            with self.assertRaises(ValueError):
                flasher.validate_container(image, model, check_model=False)

        dev = flasher.HHKBDevice.__new__(flasher.HHKBDevice)
        packets = []
        dev.send_report = packets.append
        dev.reconnect = lambda: None
        dev.read_report = lambda timeout_ms: b'\x55\x55' + packets[-1][2:3] + bytes(3)
        with patch.object(flasher.time, 'sleep'):
            self.assertTrue(dev.flash_firmware(image))
        self.assertEqual(packets[1][5:9], len(image).to_bytes(4, 'little'))
        self.assertEqual(b''.join(packet[7:] for packet in packets[2:-1]), image[2:])

        packets.clear()

        def reject_nordic(timeout_ms):
            packet = packets[-1]
            status = int(packet[2] == flasher.CMD_FIRMUP_SEND
                         and int.from_bytes(packet[5:7], 'little') == 2000)
            return b'\x55\x55' + packet[2:3] + bytes([status, 0, 0])

        dev.read_report = reject_nordic
        with patch.object(flasher.time, 'sleep'):
            with self.assertRaisesRegex(RuntimeError, r'E2 chunk 2000 at HFB offset 0x1BD52 \(Nordic\)'):
                dev.flash_firmware(image)
        self.assertEqual(packets[-1][2], flasher.CMD_FIRMUP_SEND)

    def test_info_uses_payload_offsets(self):
        response = bytearray(64)
        response[:6] = b'\x55\x55\x02\x00\x00\x39'
        response[6:15] = b'PD-KB401W'
        response[46:50] = bytes([10, 4, 2, 9])
        response[62] = 1
        dev = flasher.HHKBDevice.__new__(flasher.HHKBDevice)
        dev.send_report = lambda _: None
        dev.read_report = lambda timeout_ms: bytes(response)
        info = dev.get_info()
        self.assertEqual(info['type_number'], 'PD-KB401W')
        self.assertEqual(info['version'], 'A4.29')
        self.assertTrue(info['bank2_broken'])

    def test_invalid_crc_is_rejected_before_update(self):
        class Keyboard:
            started = False
            def __init__(self, _): pass
            def __enter__(self): return self
            def __exit__(self, *_): pass
            def get_info(self):
                return {'type_number': 'PD-KB401W', 'version': 'B4.16',
                        'raw_version': '', 'bank2_broken': False}
            def flash_firmware(self, *_args, **_kwargs):
                Keyboard.started = True
                return True
        bad = bytearray(self.good)
        bad[4] ^= 1
        with tempfile.NamedTemporaryFile() as image:
            image.write(bad)
            image.flush()
            args = ['hhkb_flasher.py', image.name]
            with patch.object(flasher, 'find_hhkb_device', return_value={'product_id': 32}), \
                 patch.object(flasher, 'HHKBDevice', Keyboard), patch.object(sys, 'argv', args):
                with self.assertRaisesRegex(ValueError, 'CRC'): flasher.main()
            self.assertFalse(Keyboard.started)

    def test_cli_refuses_raw_hybrid_before_writing(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "hybrid.bin"
            image.write_bytes(self.good[4:12])
            with patch.object(flasher, "find_hhkb_device", return_value={"product_id": 32}), \
                 patch.object(flasher, "HHKBDevice") as device, \
                 patch.object(sys, "argv", ["hhkb_flasher.py", str(image)]):
                keyboard = device.return_value.__enter__.return_value
                keyboard.get_info.return_value = dict(
                    type_number="PD-KB800B", version="B4.16", raw_version="", bank2_broken=False
                )
                with self.assertRaisesRegex(ValueError, "Hybrid requires a complete model-matched HFB"):
                    flasher.main()
                keyboard.flash_firmware.assert_not_called()

    def test_cli_info_does_not_open_firmware_or_write(self):
        with patch.object(flasher, "find_hhkb_device", return_value={"product_id": 32}), \
             patch.object(flasher, "HHKBDevice") as device, \
             patch.object(sys, "argv", ["hhkb_flasher.py", "--info", "missing.hfb"]):
            keyboard = device.return_value.__enter__.return_value
            keyboard.get_info.return_value = dict(
                type_number="PD-KB401B", version="A4.29", raw_version="", bank2_broken=False
            )
            flasher.main()
            keyboard.get_info.assert_called_once()
            keyboard.flash_firmware.assert_not_called()

    def test_cli_wraps_classic_binary_and_verifies_dmk_after_transfer(self):
        with tempfile.TemporaryDirectory() as directory:
            image = Path(directory) / "classic.bin"
            raw = self.good[4:12] + b"DMKHHKB1|test"
            image.write_bytes(raw)
            with patch.object(flasher, "find_hhkb_device", return_value={"product_id": 32}), \
                 patch.object(flasher, "HHKBDevice") as device, \
                 patch.object(flasher, "verify_dmk_after_flash", return_value=({}, 12)) as verify, \
                 patch.object(sys, "argv", ["hhkb_flasher.py", str(image)]):
                keyboard = device.return_value.__enter__.return_value
                keyboard.get_info.return_value = dict(
                    type_number="PD-KB401B", version="A4.29", raw_version="", bank2_broken=False
                )
                keyboard.flash_firmware.return_value = True
                flasher.main()
                container = keyboard.flash_firmware.call_args.args[0]
                self.assertEqual(container[4:4 + len(raw)], raw)
                self.assertEqual(flasher.validate_container(container, "AHHX01"), "AHHX01")
                device.return_value.__exit__.assert_called_once()
                verify.assert_called_once_with()

    def test_via_transition_requires_flag(self):
        via = {'product_string': 'HHKB Professional', 'path': b'via'}
        with patch.object(sys, 'argv', ['flasher', 'image.hfb']), \
             patch.object(flasher, 'find_hhkb_device', return_value=None), \
             patch.object(flasher, 'find_dmk_via_device', return_value=via), \
             patch.object(flasher, 'enter_via_recovery') as transition:
            with self.assertRaisesRegex(SystemExit, '--via-bank1'):
                flasher.main()
            transition.assert_not_called()

    def test_via_recovery_sequence(self):
        writes = []
        def reply(size, timeout_ms):
            packet = bytearray(writes[-1][1:])
            if packet[:3] == bytes((8, 0, 37)):
                packet[3] = 1
            return packet
        handle = types.SimpleNamespace(open_path=lambda _: None, close=lambda: None,
                                       set_nonblocking=lambda _: None, read=reply,
                                       write=lambda data: (writes.append(data), len(data))[1])
        with patch.object(flasher.hid, 'device', return_value=handle, create=True), \
             patch.object(flasher, 'find_hhkb_device', return_value={'path': b'bank1'}) as find:
            self.assertEqual(flasher.enter_via_recovery({'path': b'via'}), {'path': b'bank1'})
            find.assert_called_once_with(include_dmk=False)
        self.assertEqual([tuple(p[1:5]) for p in writes],
                         [(8,0,64,0), (7,0,37,1), (8,0,37,0), (7,0,64,1)])

    def test_verify_dmk_after_flash_checks_vid_pid_and_via(self):
        written = []
        closed = []
        handle = types.SimpleNamespace(
            open_path=lambda path: None,
            set_nonblocking=lambda value: None,
            write=lambda data: (written.append(bytes(data)), len(data))[1],
            read=lambda size, timeout_ms=2000: b'\x01\x00\x0c' + b'\x00' * (size - 3),
            close=lambda: closed.append(True),
        )
        dmk_dev = {'path': b'dmk-via', 'usage_page': 0xFF60, 'usage': 0x61}
        with patch.object(flasher.hid, 'enumerate', side_effect=[[], [dmk_dev]], create=True), \
             patch.object(flasher.hid, 'device', return_value=handle, create=True), \
             patch.object(flasher.time, 'sleep'), \
             patch.object(flasher.time, 'monotonic', side_effect=[0.0, 0.1, 0.2]):
            dev_info, proto = flasher.verify_dmk_after_flash(timeout_sec=5.0)
        self.assertEqual(dev_info, dmk_dev)
        self.assertEqual(proto, 0x000C)
        self.assertEqual(written[0][:2], b'\x00\x01')
        self.assertEqual(len(written[0]), 33)
        self.assertEqual(closed, [True])

if __name__ == '__main__': unittest.main()
