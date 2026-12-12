#!/usr/bin/env python3
"""
HHKB Flasher CLI (Open-Source Firmware Updater for Happy Hacking Keyboard)
========================================================================

Communicates directly with HHKB Classic and Hybrid via USB Raw HID
(Vendor ID: 0x04FE, UsagePage: 0xFF00, Usage: 0x01) to read device info
and flash firmware into STM32L072 Bank 2 (0x08010000).

Supports:
- Flashing Classic and Hybrid .hfb containers via the PFU E0–E3 protocol.
- Flashing raw .bin firmware (64 KB) by packaging it on the fly into .hfb.
- Bypassing official PFU version downgrade restrictions.
- Local CRC and model compatibility checks before starting an update.

Protocol Notes (from tmk research & reverse engineering):
- Cmd 0x02: Read ID & Version (response: 55 55 02 00 00 39 [data...])
- Cmd 0xE0: Enter Firmup Mode
- Cmd 0xE1: Firmup Start (Length: 65,570 [22 00 01 00], CRC16, erase Bank 2)
- Cmd 0xE2: Send chunk (Header: E2 00 <len> <seq_lo> <seq_hi> [payload])
- Cmd 0xE3: Firmup End (device verification/reboot; response status unverified)
"""

from pathlib import Path

import argparse
import os
import re
import sys
import time

from make_hfb import CLASSIC_VERSIONS, parse_version_bytes

try:
    import hid
except ImportError:
    print("Error: 'hidapi' package is required.\nRun: pip install hidapi (or: uv run --with hidapi python3 ...)", file=sys.stderr)
    sys.exit(1)

PFU_VID = 0x04FE
PFU_USAGE_PAGE = 0xFF00
PFU_USAGE = 0x01

DMK_VID = 0xCAFE
DMK_PID = 0x4014
VIA_USAGE_PAGE = 0xFF60
VIA_USAGE = 0x61
VIA_REPORT_SIZE = 32
VIA_CMD_GET_PROTOCOL_VERSION = 0x01

REPORT_SIZE = 64
CLASSIC_HFB_SIZE = 65570
HYBRID_HFB_SIZE = 282672
HYBRID_MODELS = {"AHUX01", "AHJX01"}
STM32_END = 4 + 65536
CHUNK_PAYLOAD_SIZE = 57  # 7-byte header plus 57 data bytes fills a 64-byte HID report
FIRMUP_REENUMERATION_DELAY_SEC = 10

CMD_GET_INFO = 0x02
CMD_FIRMUP_MODE = 0xE0
CMD_FIRMUP_START = 0xE1
CMD_FIRMUP_SEND = 0xE2
CMD_FIRMUP_END = 0xE3

REQ_HEADER = bytes([0xAA, 0xAA])
RESP_HEADER = bytes([0x55, 0x55])

def compute_crc16_mcrf4xx(data: bytes) -> int:
    """Computes CRC-16/MCRF4XX (poly 0x1021 reflected -> 0x8408, init 0xFFFF, no final XOR)."""
    crc = 0xFFFF
    for b in data:
        cur = (crc ^ b) & 0xFF
        for _ in range(8):
            if cur & 1:
                cur = (cur >> 1) ^ 0x8408
            else:
                cur >>= 1
        crc = (crc >> 8) ^ cur
    return crc

def wrap_binary_to_hfb(raw_bin: bytes, model: str = "AHHX01", version_bytes: bytes = bytes([0x0A, 0x04, 0x05, 0x00])) -> bytes:
    """Wraps raw 64 KB binary into standard 65,570-byte .hfb container."""
    if len(raw_bin) > 65536:
        raise ValueError(f"Firmware exceeds 64 KB ({len(raw_bin)} bytes)")
    padded = raw_bin + b"\xFF" * (65536 - len(raw_bin))

    inner_tag = compute_crc16_mcrf4xx(padded).to_bytes(2, "little")
    model_bytes = model.encode('ascii')[:6].ljust(6, b'\x00')
    postfix = (b"\xFF" * 14) + model_bytes + version_bytes + (b"\xFF" * 6)

    body = inner_tag + padded + postfix
    outer_crc = compute_crc16_mcrf4xx(body).to_bytes(2, "little")
    return outer_crc + body

# Match a complete hardware family, including colour/legend and C/C1 revisions.
# Classic Type-S remains separate from Classic; 800/820 distinguish ANSI/JIS.
MODEL_PATTERNS = {
    "AHHX01": r"PD-KB401[BW]N?",
    "AHHS01": r"PD-KB401[BWY]N?SC[0-9]*",
    "AHKS01": r"PD-KB421[BWY]N?SC[0-9]*",
    "AHUX01": r"PD-KB800[BWY]N?(?:S(?:C[0-9]*)?)?",
    "AHJX01": r"PD-KB820[BWY]N?(?:S(?:C[0-9]*)?)?",
}


def device_model(type_number: str):
    """Map PFU-reported part numbers to their compatible HFB family."""
    name = type_number.upper().strip()
    for model, pattern in MODEL_PATTERNS.items():
        if re.fullmatch(pattern, name):
            return model
    return None


def validate_container(data: bytes, expected_model=None, *, check_crc=True, check_model=True):
    """Validate the complete HFB before sending any update command."""
    if len(data) not in (CLASSIC_HFB_SIZE, HYBRID_HFB_SIZE):
        raise ValueError("Expected a 65,570-byte Classic or 282,672-byte Hybrid HFB")
    model = data[-16:-10].decode("ascii", errors="replace")
    hybrid = len(data) == HYBRID_HFB_SIZE
    if hybrid != (model in HYBRID_MODELS) or (expected_model is not None and
            hybrid != (expected_model in HYBRID_MODELS)):
        raise ValueError("HFB size, container model and device family must agree")
    if hybrid and expected_model != model:
        raise ValueError(f"Hybrid HFB model {model!r} does not match keyboard {expected_model!r}")
    if check_crc:
        outer = int.from_bytes(data[:2], "little")
        inner = int.from_bytes(data[2:4], "little")
        if outer != compute_crc16_mcrf4xx(data[2:]):
            raise ValueError("Invalid HFB outer CRC")
        if inner != compute_crc16_mcrf4xx(data[4:STM32_END]):
            raise ValueError("Invalid HFB firmware CRC")
    if check_model:
        if expected_model is None:
            raise ValueError("Cannot determine keyboard model; use --skip-model-check only if intentional")
        if model != expected_model:
            raise ValueError(f"Firmware model {model!r} does not match keyboard {expected_model}")
    return model

def is_dmk_pfu_interface(device):
    if device.get("usage_page"):
        return device["usage_page"] == PFU_USAGE_PAGE and device.get("usage") == PFU_USAGE
    path = os.fsdecode(device["path"])
    if sys.platform.startswith("linux") and re.fullmatch(r"\d+-[\d.]+:\d+\.\d+", path):
        interface = Path("/sys/bus/usb/devices") / path
        for descriptor in interface.glob("*/report_descriptor"):
            try:
                if descriptor.read_bytes().startswith(bytes.fromhex("06 00 ff 09 01 a1 01")):
                    return True
            except OSError:
                continue
    return False


def find_hhkb_device(product_id=None, include_dmk=True):
    """Locate matching HHKB device with UsagePage 0xFF00 / Usage 0x01.

    PFU's firmware and Bank 1 use VID 0x04FE. A running DMK image built with HHKB_PFU_CHANNEL
    exposes the same vendor interface under its own VID/PID; it answers 0x02 and hands over to Bank 1
    on 0xE0, so it can be updated without DIP 6."""
    devices = hid.enumerate(PFU_VID)
    matches = []
    for d in devices:
        if product_id is not None and d["product_id"] != product_id:
            continue
        up = d.get("usage_page", 0)
        if up == PFU_USAGE_PAGE or up == 0:
            matches.append(d)


    for d in matches:
        if d.get("usage_page") == PFU_USAGE_PAGE and d.get("usage") == PFU_USAGE:
            return d
    # The hidapi libusb backend reports zero usage values for all interfaces.
    # On the Classic, the PFU vendor interface is interface 2.
    for d in matches:
        if d.get("usage_page") == 0 and d.get("interface_number") == 2:
            return d
    if include_dmk and product_id is None:
        return next((d for d in hid.enumerate(DMK_VID, DMK_PID) if is_dmk_pfu_interface(d)), None)
    return None

def find_dmk_via_device():
    """Locate DMK keyboard (0xCAFE:0x4014) VIA Raw HID interface (0xFF60 / 0x61)."""
    devices = hid.enumerate(DMK_VID, DMK_PID)
    for d in devices:
        if d.get("usage_page") == VIA_USAGE_PAGE and d.get("usage") == VIA_USAGE:
            return d
    for d in devices:
        if d.get("usage_page", 0) == 0 and d.get("interface_number") == 1:
            return d
    return None

def check_via_protocol(dev_info, timeout_ms=2000):
    """Send VIA GET_PROTOCOL_VERSION (0x01) and return protocol version."""
    handle = hid.device()
    handle.open_path(dev_info["path"])
    try:
        handle.set_nonblocking(False)
        packet = bytes([VIA_CMD_GET_PROTOCOL_VERSION]) + b"\x00" * (VIA_REPORT_SIZE - 1)
        written = handle.write(b"\x00" + packet)
        if written != len(packet) + 1:
            raise IOError(f"VIA write failed (wrote {written} bytes)")
        reply = bytes(handle.read(VIA_REPORT_SIZE, timeout_ms=timeout_ms))
        if len(reply) < 3 or reply[0] != VIA_CMD_GET_PROTOCOL_VERSION:
            raise IOError(f"Unexpected VIA response: {reply[:8]!r}")
        return (reply[1] << 8) | reply[2]
    finally:
        try:
            handle.close()
        except Exception:
            pass

def verify_dmk_after_flash(timeout_sec=15.0):
    """Wait for rebooted DMK device (0xCAFE:0x4014) and verify VIA Raw HID."""
    deadline = time.monotonic() + timeout_sec
    last_error = None
    while time.monotonic() < deadline:
        dev_info = find_dmk_via_device()
        if dev_info is not None:
            try:
                proto = check_via_protocol(dev_info)
                return dev_info, proto
            except OSError as exc:
                last_error = exc
        time.sleep(0.2)
    message = f"DMK device (0x{DMK_VID:04X}:0x{DMK_PID:04X}) with VIA HID did not appear"
    if last_error is not None:
        message += f": {last_error}"
    raise TimeoutError(message) from last_error

class HHKBDevice:
    def __init__(self, dev_info):
        self.dev_info = dev_info
        self.handle = hid.device()
        self.handle.open_path(dev_info["path"])
        self.handle.set_nonblocking(False)

    def close(self):
        try:
            self.handle.close()
        except Exception:
            pass

    def reconnect(self, timeout_sec=10):
        """Reopen the PFU HID interface after Firmup Mode resets USB."""
        self.close()
        # Keymap Tool waits after E0. libusb can still open the old interface
        # before the reset, and the replacement can have the same USB path.
        time.sleep(FIRMUP_REENUMERATION_DELAY_SEC)
        deadline = time.monotonic() + timeout_sec
        last_error = None
        while time.monotonic() < deadline:
            # Bank 1 comes back under PFU's own VID/PID, whichever firmware answered E0.
            if self.dev_info.get("vendor_id", PFU_VID) == PFU_VID:
                dev_info = find_hhkb_device(self.dev_info["product_id"])
            else:
                dev_info = find_hhkb_device(None, include_dmk=False)
            if dev_info is not None:
                try:
                    handle = hid.device()
                    handle.open_path(dev_info["path"])
                    handle.set_nonblocking(False)
                    self.handle = handle
                    self.dev_info = dev_info
                    return
                except OSError as exc:
                    last_error = exc
                    try:
                        handle.close()
                    except Exception:
                        pass
            time.sleep(0.1)
        message = "PFU HID interface did not return after Firmup Mode"
        if last_error is not None:
            message += f": {last_error}"
        raise TimeoutError(message) from last_error

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_val, exc_tb):
        self.close()

    def send_report(self, data: bytes):
        """Send a 64-byte report to the keyboard."""
        if len(data) > REPORT_SIZE:
            raise ValueError(f"Packet too large ({len(data)} > {REPORT_SIZE})")
        packet = data + b"\x00" * (REPORT_SIZE - len(data))
        res = self.handle.write(b"\x00" + packet)
        if res != len(packet) + 1:
            raise IOError(f"Incomplete HID write: {res} bytes")
        return res

    def read_report(self, timeout_ms=5000) -> bytes:
        """Read a 64-byte response report from the keyboard."""
        start = time.monotonic()
        timeout_sec = timeout_ms / 1000.0
        while time.monotonic() - start < timeout_sec:
            remaining_ms = max(1, int((timeout_sec - (time.monotonic() - start)) * 1000))
            res = self.handle.read(REPORT_SIZE, timeout_ms=remaining_ms)
            if res:
                return bytes(res)
        raise TimeoutError("Device did not respond within timeout")

    def get_info(self):
        """Query keyboard model and current firmware version (Cmd 0x02)."""
        req = REQ_HEADER + bytes([CMD_GET_INFO, 0x00, 0x00, 0x00])
        self.send_report(req)
        resp = self.read_report(timeout_ms=3000)

        if not resp.startswith(RESP_HEADER + bytes([CMD_GET_INFO])):
            raise RuntimeError(f"Unexpected response to GetInfo: {resp[:8].hex()}")

        # The payload starts at EEPROM 0x310. Version fields correspond to
        # 0x338 and 0x340; their relationship to the active code is unverified.
        type_str = resp[6:26].split(b"\x00")[0].decode("ascii", errors="ignore").strip()
        ver_raw = resp[46:50]

        # Format version string correctly: e.g. [0A 04 02 09] -> "A4.29", [0A 08 00 03] -> "A8.03"
        if len(ver_raw) == 4 and (ver_raw[0] == 0x0A or ver_raw[0] == 0x0B):
            prefix = "A" if ver_raw[0] == 0x0A else "B"
            ver_str = f"{prefix}{ver_raw[1]:X}.{ver_raw[2]:X}{ver_raw[3]:X}"
        else:
            ver_str = ver_raw.decode("ascii", errors="ignore").strip()

        # The documented response has a 57-byte payload, ending at byte 62.
        bank2_broken = (resp[62] == 0x01) if len(resp) > 62 else None

        return {
            "type_number": type_str or "Unknown HHKB",
            "version": ver_str or "Unknown",
            "raw_version": ver_raw.hex(),
            "bank2_broken": bank2_broken,
        }

    def flash_firmware(self, hfb_container: bytes, progress_cb=None):
        """
        Execute authentic firmware update sequence:
        0xE0 -> 0xE1 (container size and CRC) -> 0xE2 (send chunks) -> 0xE3
        """
        if len(hfb_container) not in (CLASSIC_HFB_SIZE, HYBRID_HFB_SIZE):
            raise ValueError(f"Unsupported HFB size: {len(hfb_container)} bytes")
        hybrid = len(hfb_container) == HYBRID_HFB_SIZE

        def require_ack(response, command, stage):
            if not response.startswith(RESP_HEADER + bytes([command])):
                raise RuntimeError(f"{stage}: unexpected reply {response[:6].hex(' ')}")
            if hybrid and (len(response) < 4 or response[3] != 0):
                raise RuntimeError(f"{stage}: device rejected command ({response[:6].hex(' ')})")

        outer_crc_bytes = hfb_container[0:2]

        # 1. Cmd E0: Enter Firmup Mode
        req_e0 = REQ_HEADER + bytes([CMD_FIRMUP_MODE, 0x00, 0x00, 0x00])
        self.send_report(req_e0)
        resp = self.read_report(timeout_ms=3000)
        require_ack(resp, CMD_FIRMUP_MODE, "E0 enter update mode")

        print("Waiting for the PFU update interface to reconnect...")
        self.reconnect()

        # 2. Cmd E1: Firmup Start
        # Format matching tmk capture: e1 00 08 22 00 01 00 <CRC_LSB> <CRC_MSB> 00 00
        # 0x00010022 = 65,570 in little-endian (22 00 01 00)
        size_bytes = len(hfb_container).to_bytes(4, "little")
        req_e1 = REQ_HEADER + bytes([CMD_FIRMUP_START, 0x00, 0x08]) + size_bytes + outer_crc_bytes + bytes([0x00, 0x00])
        self.send_report(req_e1)

        # Flash erase Bank 2 takes up to 10 seconds
        resp = self.read_report(timeout_ms=15000)
        require_ack(resp, CMD_FIRMUP_START, "E1 start update")

        time.sleep(0.2)

        # 3. Cmd E2: Send chunks. PFU sends the container without its outer CRC.
        # Format matching tmk capture: e2 00 <len> <seq_lo> <seq_hi> <payload>
        payload = hfb_container[2:]
        total_bytes = len(payload)
        offset = 0
        seq = 0

        while offset < total_bytes:
            chunk = payload[offset : offset + CHUNK_PAYLOAD_SIZE]
            chunk_len = len(chunk)
            length_byte = chunk_len + 2  # data + 2 bytes sequence
            seq_bytes = seq.to_bytes(2, "little")

            packet = REQ_HEADER + bytes([CMD_FIRMUP_SEND, 0x00, length_byte]) + seq_bytes + chunk
            self.send_report(packet)

            stage = f"E2 chunk {seq} at HFB offset 0x{offset + 2:X}"
            if hybrid:
                if offset + 2 >= STM32_END:
                    stage += " (Nordic)"
                elif offset + 2 + chunk_len > STM32_END:
                    stage += " (STM32/Nordic boundary)"
            try:
                resp = self.read_report(timeout_ms=3000)
            except TimeoutError as exc:
                raise TimeoutError(f"{stage}: timed out waiting for acknowledgement") from exc
            require_ack(resp, CMD_FIRMUP_SEND, stage)

            offset += chunk_len
            seq += 1

            if progress_cb:
                progress_cb(offset, total_bytes)

        time.sleep(0.2)

        # 4. Cmd E3: Firmup End. Prefix alone does not verify device status.
        req_e3 = REQ_HEADER + bytes([CMD_FIRMUP_END, 0x00, 0x00, 0x00])
        self.send_report(req_e3)
        try:
            resp = self.read_report(timeout_ms=5000)
            require_ack(resp, CMD_FIRMUP_END, "E3 finalize update")
            return True
        except TimeoutError:
            return False

def print_progress(current, total):
    percent = (current / total) * 100
    bar_len = 40
    filled = int(bar_len * current // total)
    bar = "=" * filled + "-" * (bar_len - filled)
    sys.stdout.write(f"\rFlashing: [{bar}] {percent:5.1f}% ({current}/{total} bytes)")
    sys.stdout.flush()

def via_product_name(device):
    name = device.get("product_string")
    if name:
        return name
    # Linux libusb can omit strings and encode the topology in its HID path.
    path = os.fsdecode(device["path"])
    match = re.fullmatch(r"(\d+-[\d.]+):\d+\.\d+", path)
    if sys.platform.startswith("linux") and match:
        try:
            return (Path("/sys/bus/usb/devices") / match[1] / "product").read_text().strip()
        except OSError:
            pass
    return ""


def enter_via_recovery(via, timeout_sec=15):
    handle = hid.device()
    handle.open_path(via["path"])
    def exchange(command, control, value=0):
        request = bytes((command, 0, control, value)).ljust(VIA_REPORT_SIZE, b"\0")
        if handle.write(b"\0" + request) != VIA_REPORT_SIZE + 1:
            raise IOError("Incomplete VIA recovery write")
        reply = bytes(handle.read(VIA_REPORT_SIZE, timeout_ms=2000))
        if len(reply) != VIA_REPORT_SIZE or reply[:3] != request[:3]:
            raise IOError("VIA recovery unavailable or rejected (check firmware support and DIP 6 OFF)")
        return reply[3]
    try:
        handle.set_nonblocking(False)
        exchange(0x08, 64)  # Probe support before arming reset controls.
        try:
            exchange(0x07, 37, 1)
            if exchange(0x08, 37) != 1:
                raise IOError("VIA recovery did not arm")
            exchange(0x07, 64, 1)  # Return to Bank 1 preserving EEPROM.
        except OSError:
            try:
                exchange(0x07, 37, 0)
            except OSError:
                pass
            raise
    finally:
        handle.close()
    deadline = time.monotonic() + timeout_sec
    while time.monotonic() < deadline:
        device = find_hhkb_device(include_dmk=False)
        if device is not None:
            return device
        time.sleep(0.1)
    raise TimeoutError("VIA recovery acknowledged, but the Bank 1 HID interface did not appear")


def prepare_image(args, expected_model, *, via_preflight=False):
    fw_path = args.firmware
    if not os.path.isfile(fw_path):
        print(f"Error: File not found: {fw_path}", file=sys.stderr)
        sys.exit(1)

    with open(fw_path, "rb") as f:
        data = f.read()

    if via_preflight and expected_model is None:
        if len(data) in (CLASSIC_HFB_SIZE, HYBRID_HFB_SIZE):
            expected_model = data[-16:-10].decode('ascii', errors='replace')
        else:
            expected_model = args.model
        if expected_model not in MODEL_PATTERNS:
            raise ValueError('A recognized HFB model or --model for raw firmware is required before VIA recovery')
    if len(data) in (CLASSIC_HFB_SIZE, HYBRID_HFB_SIZE):
        hfb_container = data
        raw_payload = data[4:STM32_END]
    elif 8 <= len(data) <= 65536:
        if expected_model in HYBRID_MODELS:
            raise ValueError("Hybrid requires a complete model-matched HFB; use the Hybrid packer first")
        print("Wrapping raw binary into .hfb container...")
        model = args.model or expected_model
        if model is None:
            raise ValueError("Unknown keyboard model: specify --model for a raw binary")
        version = parse_version_bytes(CLASSIC_VERSIONS[model])
        hfb_container = wrap_binary_to_hfb(data, model=model, version_bytes=version)
        raw_payload = hfb_container[4:4+65536]
    else:
        raise ValueError(f"Invalid file size: {len(data)} bytes")

    model = validate_container(hfb_container, expected_model, check_crc=not args.skip_crc,
                               check_model=not args.skip_model_check)
    print(f"Container model: {model}; CRC check: {'skipped' if args.skip_crc else 'passed'}; "
          f"model check: {'skipped' if args.skip_model_check else 'passed'}")

    # Sanity check vector table from payload offset 4
    initial_sp = int.from_bytes(raw_payload[0:4], "little")
    reset_vector = int.from_bytes(raw_payload[4:8], "little")
    print(f"Payload Initial SP: 0x{initial_sp:08X}, Reset Vector: 0x{reset_vector:08X}")

    # Check Bank 2 address range (0x08010000 - 0x08020000)
    if not (0x08010000 <= (reset_vector & ~1) < 0x08020000 and reset_vector & 1) and not args.force:
        print("Warning: Reset vector does not point into Bank 2 (0x08010000-0x08020000).")
        print("Use --force if you intentionally want to flash this image.")
        confirm = input("Continue anyway? (y/N): ").strip().lower()
        if confirm != "y":
            print("Aborted.")
            sys.exit(1)

    return hfb_container


def main():
    parser = argparse.ArgumentParser(
        description="PFU HID flasher for HHKB Classic and Hybrid (ANSI, JIS, Type-S)"
    )
    parser.add_argument("firmware", nargs="?", help="Path to .bin or .hfb firmware file to flash")
    parser.add_argument("--via-bank1", action="store_true",
                        help="Use VIA to enter Bank 1 before flashing (preserves settings, invalidates Bank 2)")
    parser.add_argument("--info", action="store_true", help="Read device information only (no flashing)")
    parser.add_argument("--force", action="store_true", help="Bypass Bank 2 reset-vector check")
    parser.add_argument("--skip-crc", action="store_true", help="Skip both HFB CRC checks")
    parser.add_argument("--skip-model-check", action="store_true", help="Skip HFB/device model check")
    parser.add_argument("--skip-verify", action="store_true", help="Skip post-flash DMK VID/PID and VIA check")
    parser.add_argument("--model", choices=CLASSIC_VERSIONS, help="Model ID to use when wrapping a raw .bin")
    args = parser.parse_args()

    print("=== HHKB Open Flasher CLI ===")
    print(f"Searching for connected HHKB keyboards (VID 0x04FE, or DMK 0x{DMK_VID:04X}:0x{DMK_PID:04X} with its PFU channel)...")
    if args.via_bank1 and find_hhkb_device(include_dmk=False):
        sys.exit("PFU device already connected. Use the default PFU path, or disconnect it before VIA recovery.")
    dev_info = None if args.via_bank1 else find_hhkb_device()

    prepared = None
    if not dev_info:
        via = find_dmk_via_device()
        if via is None:
            raise RuntimeError("No PFU update interface or DMK VIA keyboard found")
        if "HHKB" not in via_product_name(via).upper():
            raise ValueError("DMK VIA device does not identify itself as HHKB")
        if args.info or not args.firmware:
            print(f"Running DMK HHKB, VIA protocol {check_via_protocol(via)}. VIA recovery available with --via-bank1.")
            return
        if not args.via_bank1:
            sys.exit("PFU update channel unavailable. Use --via-bank1 for VIA recovery.")
        paths = {d["path"] for d in hid.enumerate(DMK_VID, DMK_PID)
                 if d.get("interface_number") == via.get("interface_number")}
        if len(paths) != 1:
            raise ValueError("Connect one DMK keyboard at a time for VIA recovery")
        prepared = prepare_image(args, None, via_preflight=True)
        print("Entering Bank 1 via VIA. DMK settings are preserved.")
        dev_info = enter_via_recovery(via)

    print(f"Found HHKB: {dev_info.get('product_string', 'Keyboard')} (PID: 0x{dev_info['product_id']:04X})")

    with HHKBDevice(dev_info) as kbd:
        info = kbd.get_info()
        print(f"  Model       : {info['type_number']}")
        print(f"  Bank 2 version field (unverified): {info['version']} (raw: {info['raw_version']})")
        if info['bank2_broken']:
            print("  Bank 2 State: BROKEN (Running in Bank 1 recovery bootloader)")

        if args.info or not args.firmware:
            print("\nDevice query completed successfully.")
            return

        expected_model = device_model(info['type_number'])
        if prepared is None:
            hfb_container = prepare_image(args, expected_model)
        else:
            hfb_container = prepared
            validate_container(hfb_container, expected_model, check_crc=False, check_model=not args.skip_model_check)

        print("\nStarting firmware update process...")
        start_time = time.time()
        acknowledged = kbd.flash_firmware(hfb_container, progress_cb=print_progress)
        print("\n\nTransfer finished in {:.2f}s.".format(time.time() - start_time))
        if acknowledged:
            print("Final command acknowledged; verify the device after reboot.")
        else:
            print("No final acknowledgement: update result is unconfirmed. Verify the device after reboot.")

    if not args.skip_verify and b"DMKHHKB1|" in hfb_container:
        print(f"\nWaiting for DMK device (0x{DMK_VID:04X}:0x{DMK_PID:04X}) and checking VIA...")
        try:
            _, proto = verify_dmk_after_flash()
            print(f"Verified DMK device (0x{DMK_VID:04X}:0x{DMK_PID:04X}), VIA protocol 0x{proto:04X}.")
        except Exception as exc:
            print(f"Post-flash verification failed: {exc}")
            sys.exit(1)

if __name__ == "__main__":
    main()
