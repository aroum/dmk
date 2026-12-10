#!/usr/bin/env python3
"""HHKB Studio MAIN flasher — stock <-> DMK, double-clickable GUI.

Reuses the validated wire protocol from firmup.py (same directory) but talks
hidapi directly so it is immune to the Chrome/WebHID/IOKit stall on macOS.

Run directly:
    python3 studio_flasher_gui.py

Package into a standalone app with PyInstaller (no Python needed on target):
    pyinstaller --onefile --windowed --name "HHKB Studio Flasher" studio_flasher_gui.py
"""

import os
import queue
import sys
import threading
import time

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
    stock = find_device(hidmod, APP_INTERFACES[:1])
    if stock:
        return ("stock-app", stock[0])
    dmk = find_device(hidmod, APP_INTERFACES[1:])
    if dmk:
        return ("dmk-app", dmk[0])
    return (None, None)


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


def flash_flow(image, events):
    """Run the full flash in a worker thread; report via the `events` queue."""
    def log(msg):
        events.put(("log", msg))

    last_pct = [0]

    def progress(done, total):
        events.put(("progress", (done, total)))
        pct = done * 100 // total
        bucket = pct // 10
        if bucket != last_pct[0]:
            last_pct[0] = bucket
            events.put(("log", "Flashing… %d%% (%d/%d chunks)" % (pct, done, total)))

    try:
        if hid is None:
            raise RuntimeError("hidapi is not installed (pip install hidapi)")
        log("Detecting HHKB Studio…")
        state, path = detect_state(hid)
        if state is None:
            log("No Studio device found. Plug the keyboard in, or hold the")
            log("physical Esc key (top-left, stock position — not a remap)")
            log("while plugging in to enter the bootloader, then click Flash again.")
            events.put(("done", False))
            return

        if state == "dmk-app":
            log("If you are updating from existing DMK, enter the bootloader manually:")
            log("  • hold the physical Esc key (top-left corner — the original")
            log("    Esc position, even if remapped) and plug in the USB cable, or")
            log("  • set DIP switch 6 (SW6) ON and plug in the USB cable.")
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
    except Exception as exc:  # noqa: BLE001 - surface any failure to the user
        log("ERROR: %s" % exc)
        events.put(("done", False))


class FlasherApp:
    def __init__(self, root):
        self.root = root
        self.events = queue.Queue()
        self.image = None
        self.worker = None

        root.title("HHKB Studio Flasher")
        root.geometry("680x500")
        root.minsize(560, 420)

        pad = {"padx": 12, "pady": 6}

        top = ttk.Frame(root)
        top.pack(fill=tk.X, **pad)

        ttk.Label(top, text="Firmware image (.main.bin):").pack(anchor=tk.W)
        picker = ttk.Frame(top)
        picker.pack(fill=tk.X, pady=(2, 0))
        self.path_var = tk.StringVar(value="No image selected")
        ttk.Entry(picker, textvariable=self.path_var, state="readonly").pack(
            side=tk.LEFT, fill=tk.X, expand=True)
        ttk.Button(picker, text="Browse…", command=self.browse).pack(side=tk.LEFT, padx=(8, 0))

        self.info_var = tk.StringVar(value="")
        ttk.Label(top, textvariable=self.info_var, foreground="#555").pack(anchor=tk.W, pady=(2, 0))

        self.status_var = tk.StringVar(value="Ready")
        ttk.Label(top, textvariable=self.status_var).pack(anchor=tk.W, pady=(6, 0))

        self.progress = ttk.Progressbar(top, mode="determinate")
        self.progress.pack(fill=tk.X, pady=(4, 0))

        buttons = ttk.Frame(root)
        buttons.pack(fill=tk.X, **pad)
        self.refresh_btn = ttk.Button(buttons, text="Detect device", command=self.refresh)
        self.refresh_btn.pack(side=tk.LEFT)
        self.flash_btn = ttk.Button(buttons, text="Flash", command=self.flash, state=tk.DISABLED)
        self.flash_btn.pack(side=tk.RIGHT)

        log_frame = ttk.LabelFrame(root, text="Log")
        log_frame.pack(fill=tk.BOTH, expand=True, padx=12, pady=(6, 12))
        self.log = tk.Text(log_frame, height=12, wrap="word", state=tk.DISABLED,
                           font=("Menlo", 11))
        scroll = ttk.Scrollbar(log_frame, command=self.log.yview)
        self.log.configure(yscrollcommand=scroll.set)
        scroll.pack(side=tk.RIGHT, fill=tk.Y)
        self.log.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        self._poll()

    def _append_log(self, line):
        self.log.configure(state=tk.NORMAL)
        self.log.insert(tk.END, line + "\n")
        self.log.see(tk.END)
        self.log.configure(state=tk.DISABLED)

    def _poll(self):
        try:
            while True:
                kind, payload = self.events.get_nowait()
                if kind == "log":
                    self._append_log(payload)
                elif kind == "progress":
                    done, total = payload
                    self.progress["maximum"] = total
                    self.progress["value"] = done
                    self.status_var.set("Flashing… %d/%d chunks" % (done, total))
                elif kind == "done":
                    ok = payload
                    self.flash_btn.config(state=tk.NORMAL)
                    self.refresh_btn.config(state=tk.NORMAL)
                    if ok:
                        self.status_var.set("Flash complete")
                        messagebox.showinfo("HHKB Studio Flasher", "Flash complete.")
                    else:
                        self.status_var.set("Flash failed — see log")
        except queue.Empty:
            pass
        self.root.after(50, self._poll)

    def browse(self):
        path = filedialog.askopenfilename(
            title="Select a Studio MAIN image",
            filetypes=[("Studio MAIN", "*.bin *.main.bin"), ("All files", "*.*")])
        if not path:
            return
        try:
            with open(path, "rb") as f:
                data = f.read()
            firmup.validate_image(data)
            self.image = data
            self.path_var.set(path)
            summary = describe_image(data)
            self.info_var.set("OK: " + summary + " — valid")
            self._append_log("Image loaded: " + summary + " — suffix + CRC valid")
            self.flash_btn.config(state=tk.NORMAL)
        except (OSError, ValueError) as exc:
            self.image = None
            self.path_var.set(path)
            self.info_var.set("Invalid image: %s" % exc)
            self._append_log("Image invalid: %s" % exc)
            self.flash_btn.config(state=tk.DISABLED)

    def refresh(self):
        if hid is None:
            self.status_var.set("hidapi not installed")
            return
        state, _ = detect_state(hid)
        self.status_var.set({
            "bootloader": "Device: PFU bootloader (ready to flash)",
            "stock-app": "Device: stock firmware (will auto-enter bootloader)",
            "dmk-app": "Device: DMK firmware — enter bootloader via physical Esc key or DIP switch 6 (SW6)",
            None: "Device: none found — plug in, or hold the physical Esc key while plugging in",
        }.get(state))

    def flash(self):
        if not self.image or (self.worker and self.worker.is_alive()):
            return
        self.flash_btn.config(state=tk.DISABLED)
        self.refresh_btn.config(state=tk.DISABLED)
        self.progress["value"] = 0
        self.status_var.set("Starting…")
        self.worker = threading.Thread(target=flash_flow, args=(self.image, self.events), daemon=True)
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
