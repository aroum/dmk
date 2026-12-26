#!/usr/bin/env python3
"""Build and transfer MAIN-only HHKB Studio images over the PFU update interface."""

import argparse
from collections.abc import Iterator
from pathlib import Path
import struct
import sys
import time
import zlib

APP_BASE = 0x08008400
APP_LIMIT = 0x0802F000
STACK_MIN = 0x20000000
STACK_LIMIT = 0x2000FFF0
VECTOR_TABLE_SIZE = 0x18C
REPORT_SIZE = 64
CHUNK_SIZE = 56
# PFU bootloader PID differs by board revision: A2 rev enumerates 0x0015,
# earlier revisions enumerate 0x0016. Usage page 0xFF00 / usage 0x0001 is shared.
BOOT_INTERFACES = (
    (0x04FE, 0x0015, 0xFF00, 1),
    (0x04FE, 0x0016, 0xFF00, 1),
)
STOCK_INTERFACES = (
    # Stock vendor channel (also 0xFF60/0x61, but stock has no VIAL).
    (0x04FE, 0x0015, 0xFF60, 0x61),
    (0x04FE, 0x0016, 0xFF60, 0x61),
)
DMK_INTERFACES = (
    # DMK vendor/boot channel now uses 0xFF63 so it does not collide with the
    # VIAL/VIA Raw HID interface at 0xFF60/0x61.
    (0xCAFE, 0x4015, 0xFF63, 0x61),
)

APP_INTERFACES = STOCK_INTERFACES + DMK_INTERFACES

# USB DFU suffix header, followed by an inverted CRC-32 and Studio build fields.
SUFFIX_HEADER = struct.pack("<4H3sB", 0xFFFF, 0xDF11, 0x0483, 0x0100, b"UFD", 16)
TRAILER_SIZE = 22


def validate_vectors(application: bytes) -> None:
    if len(application) <= VECTOR_TABLE_SIZE:
        raise ValueError("MAIN image does not contain a complete vector table and code")
    stack, reset = struct.unpack_from("<II", application)
    if not STACK_MIN < stack <= STACK_LIMIT or stack % 8:
        raise ValueError("MAIN stack pointer is outside usable SRAM or misaligned")
    if not reset & 1 or not APP_BASE + VECTOR_TABLE_SIZE <= reset - 1 < APP_BASE + len(application):
        raise ValueError("MAIN reset vector must point to Thumb code inside the application")


def suffix_crc(data: bytes) -> bytes:
    return struct.pack("<I", zlib.crc32(data) ^ 0xFFFFFFFF)


def validate_image(image: bytes) -> None:
    if len(image) > APP_LIMIT - APP_BASE:
        raise ValueError("MAIN image overlaps the reserved flash region")
    application = image[:-TRAILER_SIZE]
    validate_vectors(application)
    if image[-TRAILER_SIZE:-10] != SUFFIX_HEADER or image[-10:-6] != suffix_crc(image[:-10]):
        raise ValueError("Invalid Studio MAIN suffix or CRC")


def pack_image(raw: bytes) -> bytes:
    validate_vectors(raw)
    application = raw + b"\xff" * (-len(raw) % 4)
    with_suffix = application + SUFFIX_HEADER
    image = with_suffix + suffix_crc(with_suffix) + struct.pack(">HI", 0x0224, 0)
    validate_image(image)
    return image


def extract_main_from_container(data: bytes) -> bytes | None:
    """Extract the standalone MAIN image from a PFU update container, or None.

    The 6-section container's first record is tagged "MAIN"; its 16-byte header
    stores the payload length as a big-endian uint32 at offset 12, and the
    payload starts at offset 16.
    """
    if len(data) < 16 or data[:4] != b"MAIN":
        return None
    length = int.from_bytes(data[12:16], "big")
    if not length:
        return None
    main = data[16:16 + length]
    return main if len(main) == length else None


def header(direction: int, command: int) -> bytes:
    return bytes((direction, command, command ^ 0xFF, 0))  # FirmType MAIN


def checksum(data: bytes) -> bytes:
    return bytes((sum(data) & 0xFF,))


def packets(image: bytes) -> Iterator[tuple[bytes, bytes]]:
    validate_image(image)
    start = APP_BASE.to_bytes(4, "big") + len(image).to_bytes(3, "big")
    yield header(0xF7, 0x31) + start, header(0xF6, 0x41) + start
    for offset in range(0, len(image), CHUNK_SIZE):
        chunk = image[offset:offset + CHUNK_SIZE]
        cks = checksum(chunk)
        yield (
            header(0xF7, 0x33) + offset.to_bytes(3, "big") + cks + chunk,
            header(0xF6, 0x42) + (offset + len(chunk)).to_bytes(3, "big") + cks,
        )
    yield header(0xF7, 0x34) + checksum(image), header(0xF6, 0x44) + checksum(image)


def send(device, payload: bytes, report_size: int) -> None:
    report = b"\0" + payload.ljust(report_size, b"\0")
    if device.write(report) != len(report):
        raise OSError("Short HID write")


def transfer(device, image: bytes) -> None:
    for request, expected in packets(image):
        send(device, request, REPORT_SIZE)
        reply = bytes(device.read(REPORT_SIZE, 5000))
        if not reply.startswith(expected):
            raise OSError(f"Invalid or missing PFU reply for command 0x{request[1]:02x}")
    send(device, header(0xF7, 0x63), REPORT_SIZE)


def find_device(hid, identities):
    matches = []
    for vid, pid, page, usage in identities:
        matches.extend(
            info["path"] for info in hid.enumerate(vid, pid)
            if (info.get("usage_page"), info.get("usage")) == (page, usage)
        )
    if len(matches) != 1:
        raise OSError(f"Expected one matching Studio HID interface, found {len(matches)}")
    return matches[0]


def wait_for_bootloader(hid, timeout_s=5.0):
    """Wait for the device to re-enumerate as the PFU bootloader after 0B 02."""
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        matches = [
            info["path"]
            for vid, pid, page, usage in BOOT_INTERFACES
            for info in hid.enumerate(vid, pid)
            if (info.get("usage_page"), info.get("usage")) == (page, usage)
        ]
        if matches:
            return
        time.sleep(0.1)
    raise OSError("Timed out waiting for the PFU bootloader to enumerate")


def device_action(args) -> None:
    import hid

    identities = APP_INTERFACES if args.command == "enter" else BOOT_INTERFACES
    if args.command == "flash":
        image = args.image.read_bytes()
        validate_image(image)
    device = hid.device()
    device.open_path(find_device(hid, identities))
    try:
        if args.command == "enter":
            send(device, b"\x0b\x02", 32)
            wait_for_bootloader(hid)
        else:
            transfer(device, image)
    finally:
        device.close()


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    pack = commands.add_parser("pack", help="pack a DMK raw application binary")
    pack.add_argument("raw", type=Path)
    pack.add_argument("image", type=Path)
    inspect = commands.add_parser("inspect", help="validate a standalone MAIN image without USB")
    inspect.add_argument("image", type=Path)
    commands.add_parser("enter", help="request PFU bootloader mode")
    flash = commands.add_parser("flash", help="write MAIN through an already active PFU bootloader")
    flash.add_argument("image", type=Path)
    args = parser.parse_args()

    try:
        if args.command == "pack":
            image = pack_image(args.raw.read_bytes())
            args.image.write_bytes(image)
        elif args.command == "inspect":
            image = args.image.read_bytes()
            validate_image(image)
        else:
            device_action(args)
            return 0
        print(f"MAIN: {len(image)} bytes at 0x{APP_BASE:08x}, checksum {checksum(image).hex()}")
        return 0
    except (ImportError, OSError, ValueError) as exc:
        print(f"Studio firmup: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
