import struct
import unittest

from keyboards.hhkb_studio.tools import firmup


def application(body_size=16, stack=firmup.STACK_LIMIT, reset=None):
    if reset is None:
        reset = firmup.APP_BASE + firmup.VECTOR_TABLE_SIZE + 1
    return struct.pack("<II", stack, reset).ljust(firmup.VECTOR_TABLE_SIZE, b"\0") + bytes(body_size)


class Bootloader:
    def __init__(self, fail_command=None):
        self.fail_command = fail_command
        self.writes = []
        self.received = 0

    def write(self, report):
        self.writes.append(report)
        return len(report)

    def read(self, size, timeout):
        _, lead, command, complement, target, *payload = self.writes[-1]
        assert (lead, complement, target) == (0xF7, command ^ 0xFF, 0)
        if command == self.fail_command:
            return []
        if command == 0x31:
            self.expected = int.from_bytes(bytes(payload[4:7]), "big")
            reply_command, body = 0x41, bytes(payload[:7])
        elif command == 0x33:
            offset = int.from_bytes(bytes(payload[:3]), "big")
            assert offset == self.received
            count = min(56, self.expected - offset)
            assert payload[3] == sum(payload[4:4 + count]) & 0xFF
            self.received += count
            reply_command, body = 0x42, self.received.to_bytes(3, "big") + bytes(payload[3:4])
        elif command == 0x34:
            assert self.received == self.expected
            reply_command, body = 0x44, bytes(payload[:1])
        else:
            raise AssertionError(f"Unexpected command {command:#x}")
        return (bytes((0xF6, reply_command, reply_command ^ 0xFF, 0)) + body).ljust(size, b"\0")


class FirmupTests(unittest.TestCase):
    def test_pack_pads_and_checks_suffix(self):
        raw = application(17)
        image = firmup.pack_image(raw)
        self.assertEqual(image[:-22], raw + b"\xff" * 3)
        firmup.validate_image(image)
        corrupted = image[:40] + b"\x01" + image[41:]
        with self.assertRaisesRegex(ValueError, "CRC"):
            firmup.validate_image(corrupted)

    def test_extract_main_from_container(self):
        image = firmup.pack_image(application(33))
        container = b"MAIN" + bytes(8) + len(image).to_bytes(4, "big") + image
        self.assertEqual(firmup.extract_main_from_container(container), image)
        self.assertIsNone(firmup.extract_main_from_container(image))
        self.assertIsNone(firmup.extract_main_from_container(b"MAIN" + bytes(12)))
        self.assertIsNone(firmup.extract_main_from_container(b"BT" + bytes(32)))

    def test_rejects_invalid_vectors_and_protected_ranges(self):
        for raw in (
            b"MAIN" + bytes(512),
            application(stack=0x2000FFF8),
            application(reset=firmup.APP_BASE - 1),
            application(reset=firmup.APP_BASE + firmup.VECTOR_TABLE_SIZE),
            application(firmup.APP_LIMIT - firmup.APP_BASE - firmup.VECTOR_TABLE_SIZE),
        ):
            with self.subTest(size=len(raw)), self.assertRaises(ValueError):
                firmup.pack_image(raw)

    def test_transfer_main_final_short_packet(self):
        device = Bootloader()
        image = firmup.pack_image(application())
        self.assertNotEqual(len(image) % 56, 0)
        firmup.transfer(device, image)
        self.assertEqual(device.received, len(image))
        self.assertEqual(device.writes[0][:9], bytes.fromhex("00 F7 31 CE 00 08 00 84 00"))
        self.assertEqual(device.writes[-1][:5], bytes.fromhex("00 F7 63 9C 00"))
        self.assertTrue(all(len(report) == 65 for report in device.writes))

    def test_invalid_image_does_not_write_and_bad_reply_stops_transfer(self):
        device = Bootloader(fail_command=0x33)
        with self.assertRaises(ValueError):
            firmup.transfer(device, b"BT" + bytes(1024))
        self.assertEqual(device.writes, [])
        with self.assertRaisesRegex(OSError, "0x33"):
            firmup.transfer(device, firmup.pack_image(application()))
        self.assertEqual([report[2] for report in device.writes], [0x31, 0x33])
