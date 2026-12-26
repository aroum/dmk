#!/usr/bin/env python3
"""HHKB Studio MAIN flasher — stock <-> DMK, double-clickable GUI.

Reuses the validated wire protocol from firmup.py (same directory) but talks
hidapi directly (no browser or WebHID required).

Run directly:
    python3 hhkb_studio_flasher_desktop.py

Package into a standalone app with PyInstaller (no Python needed on target):
    pyinstaller --onefile --windowed --name "HHKB Studio Flasher" hhkb_studio_flasher_desktop.py
"""

import os
import platform
import queue
import re
import sys
import threading
import time
import traceback
import webbrowser
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import firmup  # validate_image, send, packets, header, checksum, constants

try:
    import hid
except ImportError:
    hid = None

try:
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk
except ImportError:
    tk = None

REPORT_SIZE = firmup.REPORT_SIZE
CHUNK_SIZE = firmup.CHUNK_SIZE
BOOT_INTERFACES = firmup.BOOT_INTERFACES
APP_INTERFACES = firmup.APP_INTERFACES
APP_VERSION = "1.0"


def find_device(hidmod, identities):
    """Return a list of matching HID device paths for the given identities."""
    matches = []
    for vid, pid, page, usage in identities:
        for info in hidmod.enumerate(vid, pid):
            if (info.get("usage_page"), info.get("usage")) == (page, usage):
                matches.append(info["path"])
    return matches


def detect_state(hidmod):
    """Return one of ('bootloader'|'stock-app'|'dmk-app'|None, path)."""
    boot = find_device(hidmod, BOOT_INTERFACES)
    if boot:
        return ("bootloader", boot[0])
    stock = find_device(hidmod, firmup.STOCK_INTERFACES)
    if stock:
        return ("stock-app", stock[0])
    dmk = find_device(hidmod, firmup.DMK_INTERFACES)
    if dmk:
        return ("dmk-app", dmk[0])
    return (None, None)


def log_studio_devices(hidmod, log):
    """Log every Studio-relevant HID interface present, for debugging."""
    found = False
    for vid, pid, page, usage in BOOT_INTERFACES + APP_INTERFACES:
        for info in hidmod.enumerate(vid, pid):
            if (info.get("usage_page"), info.get("usage")) == (page, usage):
                log("  %04x:%04x usage %04x/%04x" % (vid, pid, page, usage))
                found = True
    if not found:
        log("  (no Studio HID interfaces present)")


def transfer_with_progress(device, image, progress):
    """Flash a MAIN image through the PFU bootloader, reporting chunk progress."""
    total_chunks = (len(image) + CHUNK_SIZE - 1) // CHUNK_SIZE
    done = 0
    for request, expected in firmup.packets(image):
        firmup.send(device, request, REPORT_SIZE)
        reply = bytes(device.read(REPORT_SIZE, 5000))
        if not reply.startswith(expected):
            raise OSError("Invalid or missing PFU reply for command 0x%02x" % request[1])
        if len(request) > 4 and request[1] == 0x33:  # a 0x33 chunk command
            done += 1
            if progress:
                progress(done, total_chunks)
    firmup.send(device, firmup.header(0xF7, 0x63), REPORT_SIZE)


def describe_image(image):
    """Human-readable image summary: size, DFU suffix type, and stored CRC-32."""
    suffix = image[-22:-10]
    ufd = suffix[8:11].decode("ascii", "replace")
    crc = int.from_bytes(image[-10:-6], "little")
    return "%d bytes, suffix %s, CRC 0x%08x" % (len(image), ufd, crc)


# Build number (big-endian uint16 at the start of the 6-byte MAIN trailer) ->
# stock version. From the A2 dossier: 0204, 0205, 0208, 0211, 0224 for B0.05..B0.09.
STOCK_BUILD_VERSIONS = {
    0x0204: "b0.05",
    0x0205: "b0.06",
    0x0208: "b0.07",
    0x0211: "b0.08",
    0x0224: "b0.09",
}


def is_stock_image(image):
    """True for a stock image (non-zero trailer tail); False for DMK/prober."""
    if len(image) < 6:
        return False
    tail = (image[-4] << 24) | (image[-3] << 16) | (image[-2] << 8) | image[-1]
    return tail != 0


def detect_stock_version(image):
    """Return the stock firmware version from the MAIN trailer, or None."""
    if not is_stock_image(image):
        return None
    build = (image[-6] << 8) | image[-5]
    return STOCK_BUILD_VERSIONS.get(build)


def flash_flow(image, events):
    """Run the full flash in a worker thread; report via the `events` queue."""
    def log(msg):
        events.put(("log", msg))

    last_pct = [0]

    def progress(done, total):
        events.put(("progress", (done, total, "Flashing")))
        pct = done * 100 // total
        bucket = pct // 10
        if bucket != last_pct[0]:
            last_pct[0] = bucket
            events.put(("log", "Flashing… %d%% (%d/%d chunks)" % (pct, done, total)))

    try:
        if hid is None:
            raise RuntimeError("hidapi is not installed (pip install hidapi)")
        log("Detecting HHKB Studio…")
        log_studio_devices(hid, log)
        state, path = detect_state(hid)
        if state is None:
            path, had_prober = recover_from_prober(events, log)
            if path:
                state = "bootloader"
            else:
                if not had_prober:
                    log("No Studio device found. Plug the keyboard in, or hold the")
                    log("physical Esc key (top-left, stock position — not a remap)")
                    log("while plugging in to enter the bootloader, then click Flash again.")
                events.put(("done", False))
                return

        if state == "dmk-app":
            log("If you are updating from existing DMK, enter the bootloader manually:")
            log("  • hold the physical Esc key (top-left corner — the original")
            log("    Esc position, even if remapped) and plug in the USB cable, or")
            log("  • set DIP 6 ON and plug in the USB cable.")
            log("Then click Flash again.")
            events.put(("done", False))
            return

        if state == "stock-app":
            log("If you are running stock firmware, entering the bootloader automatically…")
            dev = hid.device()
            dev.open_path(path)
            try:
                firmup.send(dev, b"\x0b\x02", 32)
            finally:
                dev.close()
            deadline = time.time() + 8.0
            while time.time() < deadline:
                state, path = detect_state(hid)
                if state == "bootloader":
                    break
                time.sleep(0.2)
            else:
                log("Timed out waiting for the bootloader to enumerate.")
                log("Re-plug USB and click Flash again to retry.")
                events.put(("done", False))
                return

        log("Image: " + describe_image(image))
        log("Found the PFU bootloader — flashing %d bytes…" % len(image))
        dev = hid.device()
        dev.open_path(path)
        try:
            transfer_with_progress(dev, image, progress)
        finally:
            dev.close()
        log("Done. The keyboard reboots into the new firmware.")
        events.put(("done", True))
    except Exception:
        log(traceback.format_exc())
        events.put(("done", False))


def resource_dir():
    """Directory holding bundled data files (works for source and PyInstaller)."""
    base = getattr(sys, "_MEIPASS", None)
    return base if base else os.path.dirname(os.path.abspath(__file__))


def load_prober():
    """Load and validate the bundled prober MAIN image."""
    path = os.path.join(resource_dir(), "prober.main.bin")
    with open(path, "rb") as f:
        data = f.read()
    firmup.validate_image(data)
    return data


def detect_prober():
    """Return the prober's CDC device path (1209:0001) if present, else None."""
    try:
        from serial.tools import list_ports
    except ImportError:
        return None
    for p in list_ports.comports():
        if getattr(p, "vid", None) == 0x1209 and getattr(p, "pid", None) == 0x0001:
            return p.device
    return None


def find_prober_port(timeout=15.0):
    """Poll for the prober's CDC device path (1209:0001), or return None."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        port = detect_prober()
        if port:
            return port
        time.sleep(0.3)
    return None


def wait_for_bootloader(timeout=10.0):
    """Poll until the PFU bootloader re-enumerates; return its path or None."""
    deadline = time.time() + timeout
    while time.time() < deadline:
        state, path = detect_state(hid)
        if state == "bootloader":
            return path
        time.sleep(0.2)
    return None


def recover_from_prober(events, log):
    """Handle a board stuck in the prober (CDC) state after a backup.

    Returns (bootloader_path, had_prober). had_prober is True when a prober
    was detected, so callers can skip the generic "no device" hint.
    """
    port = detect_prober()
    if not port:
        return None, False
    log("The board is running the prober (backup state) — returning to the bootloader…")
    at_boot(port)
    path = wait_for_bootloader()
    if not path:
        log("Timed out waiting for the bootloader. Re-plug USB and click again.")
    return path, True


def at_dump(port, addr, length, progress=None):
    """Dump `length` bytes from `addr` over AT+DUMP and verify CRC-32."""
    import serial
    ser = serial.Serial(port, 115200, timeout=5)
    time.sleep(0.6)
    ser.reset_input_buffer()
    data = bytearray()
    expected = addr
    crc = None
    ser.write(("AT+DUMP=%08x,%x\n" % (addr, length)).encode())
    deadline = time.time() + 300
    while time.time() < deadline:
        line = ser.readline().decode("ascii", errors="replace").strip()
        if not line:
            continue
        if line.startswith("+DUMP:"):
            m = re.match(r"\+DUMP:\s*([0-9a-fA-F]{8})\s*([0-9a-fA-F]*)", line)
            if not m:
                raise RuntimeError("bad +DUMP line: %r" % line)
            got = int(m.group(1), 16)
            if got != expected:
                raise RuntimeError("address gap: got %08x expected %08x" % (got, expected))
            chunk = bytes.fromhex(m.group(2))
            data += chunk
            expected += len(chunk)
            if progress:
                progress(len(data), length)
        elif line.startswith("+CRC:"):
            m = re.match(r"\+CRC:\s*crc32=([0-9a-fA-F]{8})\s*len=([0-9a-fA-F]+)", line)
            if not m:
                raise RuntimeError("bad +CRC line: %r" % line)
            crc = int(m.group(1), 16)
            break
        elif line.startswith("ERR"):
            raise RuntimeError("prober error: %s" % line)
    ser.close()
    if crc is None:
        raise RuntimeError("no +CRC line received")
    if len(data) != length:
        raise RuntimeError("length mismatch: got %d expected %d" % (len(data), length))
    actual = zlib.crc32(data) & 0xFFFFFFFF
    if actual != crc:
        raise RuntimeError("CRC mismatch: local %08x vs prober %08x" % (actual, crc))
    return bytes(data)


def at_boot(port):
    """Send AT+BOOT so the prober returns to the PFU bootloader."""
    import serial
    ser = serial.Serial(port, 115200, timeout=5)
    time.sleep(0.6)
    ser.write(b"AT+BOOT\n")
    time.sleep(0.5)
    ser.close()


def dump_flow(out_dir, restore_image, events):
    """Back up the full 256 KiB flash via the prober, then return to the bootloader."""
    def log(msg):
        events.put(("log", msg))

    flash_last = [0]

    def flash_progress(done, total):
        events.put(("progress", (done, total, "Flashing")))
        pct = done * 100 // total
        bucket = pct // 10
        if bucket != flash_last[0]:
            flash_last[0] = bucket
            events.put(("log", "Flashing… %d%% (%d/%d chunks)" % (pct, done, total)))

    dump_last = [0]

    def dump_progress(done, total):
        events.put(("progress", (done, total, "Backing up")))
        pct = done * 100 // total
        bucket = pct // 10
        if bucket != dump_last[0]:
            dump_last[0] = bucket
            events.put(("log", "Backing up… %d%% (%d/%d bytes)" % (pct, done, total)))

    try:
        if hid is None:
            raise RuntimeError("hidapi is not installed")
        log("Detecting HHKB Studio…")
        log_studio_devices(hid, log)
        state, path = detect_state(hid)
        if state is None:
            path, had_prober = recover_from_prober(events, log)
            if path:
                state = "bootloader"
            else:
                if not had_prober:
                    log("No Studio device found. Plug the keyboard in, or hold the")
                    log("physical Esc key while plugging in to enter the bootloader.")
                events.put(("done", False))
                return
        if state == "dmk-app":
            log("If you are updating from existing DMK, enter the bootloader manually:")
            log("  • hold the physical Esc key (top-left corner — the original")
            log("    Esc position, even if remapped) and plug in the USB cable, or")
            log("  • set DIP 6 ON and plug in the USB cable.")
            log("Then click Back up again.")
            events.put(("done", False))
            return
        if state == "stock-app":
            log("If you are running stock firmware, entering the bootloader automatically…")
            dev = hid.device()
            dev.open_path(path)
            try:
                firmup.send(dev, b"\x0b\x02", 32)
            finally:
                dev.close()
            deadline = time.time() + 8.0
            while time.time() < deadline:
                state, path = detect_state(hid)
                if state == "bootloader":
                    break
                time.sleep(0.2)
            else:
                log("Timed out waiting for the bootloader to enumerate.")
                log("Re-plug USB and click Back up again.")
                events.put(("done", False))
                return

        log("Flashing the prober image (temporarily replaces the firmware)…")
        prober = load_prober()
        dev = hid.device()
        dev.open_path(path)
        try:
            transfer_with_progress(dev, prober, flash_progress)
        finally:
            dev.close()

        log("Waiting for the prober to enumerate (1209:0001)…")
        port = find_prober_port()
        if not port:
            raise RuntimeError("prober CDC port not found (1209:0001)")

        log("Backing up the full 256 KiB flash…")
        data = at_dump(port, 0x08000000, 0x40000, dump_progress)

        log("Writing the recovery files…")
        os.makedirs(out_dir, exist_ok=True)

        def save(name, blob):
            path = os.path.join(out_dir, name)
            with open(path, "wb") as f:
                f.write(blob)
            log("Saved %s (%d bytes)" % (path, len(blob)))

        save("pfu-bootloader.bin", data[:0x8400])
        save("pfu-full-flash-with-prober.bin", data)

        timestamp = time.strftime("%Y%m%d-%H%M%S")
        if is_stock_image(restore_image):
            version = detect_stock_version(restore_image)
            fw_name = ("stock-%s-%s.main.bin" % (version, timestamp)) if version else ("stock-backup-%s.main.bin" % timestamp)
        else:
            fw_name = "dmk-%s.main.bin" % timestamp
        save(fw_name, restore_image)

        at_boot(port)

        log("Waiting for the PFU bootloader to re-enumerate…")
        boot_path = wait_for_bootloader()
        if not boot_path:
            log("Board did not return to the bootloader — re-plug USB and re-flash your firmware.")
            events.put(("done", False))
            return

        log("Restoring your firmware (%d bytes)…" % len(restore_image))
        dev = hid.device()
        dev.open_path(boot_path)
        try:
            transfer_with_progress(dev, restore_image, flash_progress)
        finally:
            dev.close()
        log("Done. The board reboots into your firmware.")
        events.put(("done", True))
    except Exception:
        log(traceback.format_exc())
        events.put(("done", False))


class FlasherApp:
    def __init__(self, root):
        self.root = root
        self.events = queue.Queue()
        self.image = None
        self.dump_image = None
        self.worker = None
        self.detect_worker = None
        self._last_device_state = None

        root.title("HHKB Studio Flasher")
        root.geometry("680x580")
        root.minsize(560, 500)

        pad = {"padx": 12, "pady": 6}

        nb = ttk.Notebook(root)
        nb.pack(fill=tk.X, **pad)

        # ---- Flash tab (widgets built here; added to the notebook after Backup) ----
        flash_tab = ttk.Frame(nb, padding=12)

        ttk.Label(flash_tab, text="Firmware image (.bin):").pack(anchor=tk.W)
        picker = ttk.Frame(flash_tab)
        picker.pack(fill=tk.X, pady=(2, 0))
        self.path_var = tk.StringVar(value="No image selected")
        ttk.Entry(picker, textvariable=self.path_var, state="readonly").pack(
            side=tk.LEFT, fill=tk.X, expand=True)
        ttk.Button(picker, text="Browse…", command=self.browse).pack(side=tk.LEFT, padx=(8, 0))

        self.info_var = tk.StringVar(value="")
        ttk.Label(flash_tab, textvariable=self.info_var, foreground="#555").pack(anchor=tk.W, pady=(2, 0))

        warn = ttk.Frame(flash_tab)
        warn.pack(fill=tk.X, pady=(10, 0))
        ttk.Label(warn, text="Make a full firmware backup first — use the Backup tab.",
                  foreground="#cc6600").pack(anchor=tk.W)
        ttk.Label(warn, text="It is the only software backup path and is lost after a bad flash.",
                  foreground="#cc6600", wraplength=600).pack(anchor=tk.W)

        self.flash_btn = ttk.Button(flash_tab, text="Flash", command=self.flash, state=tk.DISABLED)
        self.flash_btn.pack(anchor=tk.E, pady=(12, 0))

        # ---- Backup tab (first) ----
        dump_tab = ttk.Frame(nb, padding=12)
        nb.add(dump_tab, text="Backup")

        # ---- Flash tab (second) ----
        nb.add(flash_tab, text="Flash")

        ttk.Label(dump_tab, wraplength=600, justify=tk.LEFT,
                  text="Back up the full 256 KiB flash and save pfu-bootloader.bin, "
                       "pfu-full-flash-with-prober.bin and your firmware "
                       "(stock-<version>-<timestamp>.main.bin / stock-backup-<timestamp>.main.bin "
                       "for stock, dmk-<timestamp>.main.bin for DMK). It then re-flashes your "
                       "firmware so the board is back to normal.").pack(anchor=tk.W)
        ttk.Label(dump_tab, text="Firmware to restore after the backup (.bin):").pack(anchor=tk.W, pady=(10, 0))
        backup_picker = ttk.Frame(dump_tab)
        backup_picker.pack(fill=tk.X, pady=(2, 0))
        self.dump_path_var = tk.StringVar(value="No image selected")
        ttk.Entry(backup_picker, textvariable=self.dump_path_var, state="readonly").pack(
            side=tk.LEFT, fill=tk.X, expand=True)
        ttk.Button(backup_picker, text="Browse…", command=self.browse_dump).pack(side=tk.LEFT, padx=(8, 0))
        self.dump_info_var = tk.StringVar(value="")
        ttk.Label(dump_tab, textvariable=self.dump_info_var, foreground="#555").pack(anchor=tk.W, pady=(2, 0))

        self.dump_btn = ttk.Button(dump_tab, text="Back up firmware", command=self.dump, state=tk.DISABLED)
        self.dump_btn.pack(anchor=tk.E, pady=(12, 0))

        ttk.Separator(dump_tab).pack(fill=tk.X, pady=(16, 8))
        ttk.Label(dump_tab, text="Prober firmware: hhkb-studio-re by larandar (BSD 3-Clause)",
                  foreground="#555").pack(anchor=tk.W)
        link = ttk.Label(dump_tab, text="https://github.com/larandar/hhkb-studio-re",
                         foreground="#28a", cursor="hand2")
        link.pack(anchor=tk.W)
        link.bind("<Button-1>", lambda e: webbrowser.open("https://github.com/larandar/hhkb-studio-re"))

        # ---- shared status / progress / detect / log ----
        self.status_var = tk.StringVar(value="Ready")
        ttk.Label(root, textvariable=self.status_var).pack(anchor=tk.W, padx=12, pady=(4, 0))

        self.progress = ttk.Progressbar(root, mode="determinate")
        self.progress.pack(fill=tk.X, padx=12, pady=(2, 0))

        toolbar = ttk.Frame(root)
        toolbar.pack(fill=tk.X, padx=12, pady=(4, 0))
        self.refresh_btn = ttk.Button(toolbar, text="Detect device", command=self.refresh)
        self.refresh_btn.pack(side=tk.LEFT)
        self.clear_log_btn = ttk.Button(toolbar, text="Clear log", command=self.clear_log)
        self.clear_log_btn.pack(side=tk.LEFT, padx=(8, 0))
        self.export_log_btn = ttk.Button(toolbar, text="Export log", command=self.export_log)
        self.export_log_btn.pack(side=tk.LEFT, padx=(8, 0))

        log_frame = ttk.LabelFrame(root, text="Log")
        log_frame.pack(fill=tk.BOTH, expand=True, padx=12, pady=(6, 12))
        self.log = tk.Text(log_frame, height=12, wrap="word", state=tk.DISABLED,
                           font=("Menlo", 11))
        scroll = ttk.Scrollbar(log_frame, command=self.log.yview)
        self.log.configure(yscrollcommand=scroll.set)
        scroll.pack(side=tk.RIGHT, fill=tk.Y)
        self.log.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        self._append_log("HHKB Studio Flasher v" + APP_VERSION)
        self._append_log("Python " + platform.python_version() + " · " + platform.platform())

        self._auto_detect()
        self._poll()

    def _append_log(self, line):
        self.log.configure(state=tk.NORMAL)
        self.log.insert(tk.END, line + "\n")
        self.log.see(tk.END)
        self.log.configure(state=tk.DISABLED)

    def clear_log(self):
        self.log.configure(state=tk.NORMAL)
        self.log.delete("1.0", tk.END)
        self.log.configure(state=tk.DISABLED)

    def export_log(self):
        path = filedialog.asksaveasfilename(
            title="Export log",
            defaultextension=".log",
            initialdir=os.path.expanduser("~"),
            initialfile="hhkb-studio-flasher.log",
            filetypes=[("Log file", "*.log"), ("Text", "*.txt"), ("All files", "*.*")])
        if not path:
            return
        header = ("HHKB Studio Flasher v" + APP_VERSION + "\n"
                  "Python " + platform.python_version() + " · " + platform.platform() + "\n"
                  "Exported " + time.strftime("%Y-%m-%d %H:%M:%S") + "\n\n")
        with open(path, "w") as f:
            f.write(header)
            f.write(self.log.get("1.0", tk.END))
        self._append_log("Log exported to " + path)

    def _poll(self):
        try:
            while True:
                kind, payload = self.events.get_nowait()
                if kind == "log":
                    self._append_log(payload)
                elif kind == "device":
                    self._show_device_state(payload)
                elif kind == "progress":
                    done, total, label = payload
                    self.progress["maximum"] = total
                    self.progress["value"] = done
                    self.status_var.set("%s… %d/%d" % (label, done, total))
                elif kind == "done":
                    ok = payload
                    self.flash_btn.config(state=tk.NORMAL if self.image else tk.DISABLED)
                    self.refresh_btn.config(state=tk.NORMAL)
                    self.dump_btn.config(state=tk.NORMAL if self.dump_image else tk.DISABLED)
                    if ok:
                        self.status_var.set("Complete — see log")
                        messagebox.showinfo("HHKB Studio Flasher", "Complete — see log.")
                    else:
                        self.status_var.set("Failed — see log")
        except queue.Empty:
            pass
        self.root.after(50, self._poll)

    def _load_image(self, path, context):
        """Read, extract and validate an image from `path`; return (data, summary)."""
        with open(path, "rb") as f:
            data = f.read()
        extracted = firmup.extract_main_from_container(data)
        if extracted is not None:
            self._append_log("Detected the official update container (6 sections: MAIN, BT, touchpads).")
            self._append_log("Extracting the STM32 MAIN image (%d bytes) — only MAIN is flashed."
                             % len(extracted))
            data = extracted
        firmup.validate_image(data)
        summary = describe_image(data)
        self._append_log("%s image loaded: %s — suffix + CRC valid" % (context, summary))
        self._append_log("%s image path: %s" % (context, path))
        return data, summary

    def browse(self):
        path = filedialog.askopenfilename(
            title="Select a Studio MAIN image",
            initialdir=os.path.expanduser("~"),
            filetypes=[("Firmware image", "*.bin"), ("All files", "*.*")])
        if not path:
            return
        try:
            self.image, summary = self._load_image(path, "Flash")
            self.path_var.set(path)
            self.info_var.set("OK: " + summary + " — valid")
            self.flash_btn.config(state=tk.NORMAL)
        except (OSError, ValueError) as exc:
            self.image = None
            self.path_var.set(path)
            self.info_var.set("Invalid image: %s" % exc)
            self._append_log("Image invalid: %s" % exc)
            self.flash_btn.config(state=tk.DISABLED)

    def browse_dump(self):
        path = filedialog.askopenfilename(
            title="Select the firmware to restore after the backup",
            initialdir=os.path.expanduser("~"),
            filetypes=[("Firmware image", "*.bin"), ("All files", "*.*")])
        if not path:
            return
        try:
            self.dump_image, summary = self._load_image(path, "Backup")
            self.dump_path_var.set(path)
            self.dump_info_var.set("OK: " + summary + " — valid")
            self.dump_btn.config(state=tk.NORMAL)
        except (OSError, ValueError) as exc:
            self.dump_image = None
            self.dump_path_var.set(path)
            self.dump_info_var.set("Invalid image: %s" % exc)
            self._append_log("Image invalid: %s" % exc)
            self.dump_btn.config(state=tk.DISABLED)

    _DEVICE_LABELS = {
        "bootloader": "PFU bootloader (ready to flash)",
        "stock-app": "stock firmware (will auto-enter the bootloader)",
        "dmk-app": "DMK firmware (enter the bootloader via physical Esc / DIP 6)",
        "prober": "the prober (backup state — needs recovery)",
        None: "no Studio device (plug in, or hold Esc while plugging in)",
    }

    def _detect_worker(self):
        """Detect the device state off the main thread.

        hid.enumerate() on macOS can run a CFRunLoop; calling it on the Tk
        main thread lets a Tk display callback re-enter Python while the GIL
        is still held, which aborts the interpreter (PyEval_RestoreThread).
        Detect in a worker and post the result back for the main loop.
        """
        try:
            state = None
            if hid is not None:
                state, _ = detect_state(hid)
            if state is None and detect_prober():
                state = "prober"
        except Exception as exc:  # detection failures must stay non-fatal
            self.events.put(("log", "Device detection error: %s" % exc))
            state = None
        self.events.put(("device", state))

    def _show_device_state(self, state):
        label = self._DEVICE_LABELS.get(state)
        if state != self._last_device_state:
            self._last_device_state = state
            self._append_log("Detected: " + label)
        self.status_var.set("Device: " + label)

    def _start_detection(self):
        if not (self.detect_worker and self.detect_worker.is_alive()):
            self.detect_worker = threading.Thread(target=self._detect_worker, daemon=True)
            self.detect_worker.start()

    def _auto_detect(self):
        self._start_detection()
        self.root.after(1000, self._auto_detect)

    def refresh(self):
        self._start_detection()

    def flash(self):
        if not self.image or (self.worker and self.worker.is_alive()):
            return
        if not messagebox.askyesno(
                "Verify before flashing",
                "Make sure you have a recovery path before flashing:\n\n"
                "• A full backup from the Backup tab (pfu-bootloader.bin + pfu-full-flash-with-prober.bin)\n"
                "• Your current firmware .bin (to restore if needed)\n"
                "• You can reach the bootloader (hold Esc / DIP 6)\n\n"
                "Continue flashing?"):
            return
        self.flash_btn.config(state=tk.DISABLED)
        self.refresh_btn.config(state=tk.DISABLED)
        self.dump_btn.config(state=tk.DISABLED)
        self.progress["value"] = 0
        self.status_var.set("Starting…")
        self.worker = threading.Thread(target=flash_flow, args=(self.image, self.events), daemon=True)
        self.worker.start()

    def dump(self):
        if self.worker and self.worker.is_alive():
            return
        if not self.dump_image:
            messagebox.showwarning(
                "HHKB Studio Flasher",
                "Select the firmware currently on your board in the Backup tab first — "
                "it will be restored after the backup.")
            return

        # Tell the user what the board is currently running, and make sure the
        # selected restore image matches it so the backup restores the right thing.
        # Use the background detector's cached state: a fresh hid.enumerate()
        # here runs a CFRunLoop on the Tk main thread and can abort the
        # interpreter (re-entrant GIL acquisition).
        state = self._last_device_state
        if state in ("stock-app", "dmk-app"):
            current_kind = "stock" if state == "stock-app" else "DMK"
            selected_kind = "stock" if is_stock_image(self.dump_image) else "DMK"
            self._append_log("Board is currently running %s firmware." % current_kind)
            if current_kind != selected_kind:
                messagebox.showwarning(
                    "Firmware mismatch",
                    "Your board is currently running %s firmware, but the selected "
                    "image is %s.\n\nSelect the matching %s firmware in the Backup tab "
                    "so it can be restored after the backup."
                    % (current_kind, selected_kind, current_kind))
                return
        else:
            label = {"bootloader": "the PFU bootloader", "prober": "the prober",
                     None: "no Studio device"}.get(state)
            self._append_log("Board state: %s (original firmware not yet known)." % label)

        if not messagebox.askyesno(
                "Verify before backing up",
                "Backing up temporarily flashes the prober (which replaces your firmware),\n"
                "then restores the firmware selected in the Backup tab.\n\n"
                "• Your firmware is selected in the Backup tab\n"
                "• You'll choose a folder for the 3 backup files\n\n"
                "Continue?"):
            return
        out_dir = filedialog.askdirectory(
            title="Choose a folder for the firmware backup",
            initialdir=os.path.expanduser("~"))
        if not out_dir:
            return
        self.flash_btn.config(state=tk.DISABLED)
        self.refresh_btn.config(state=tk.DISABLED)
        self.dump_btn.config(state=tk.DISABLED)
        self.progress["value"] = 0
        self.status_var.set("Backing up…")
        self.worker = threading.Thread(
            target=dump_flow,
            args=(out_dir, self.dump_image, self.events),
            daemon=True)
        self.worker.start()


def main():
    if tk is None:
        print("tkinter is not available in this Python build.", file=sys.stderr)
        return 1
    root = tk.Tk()
    FlasherApp(root)
    root.mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
