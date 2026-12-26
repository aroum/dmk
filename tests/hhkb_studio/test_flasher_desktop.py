"""Unit tests for the HHKB Studio desktop flasher (hhkb_studio_flasher_desktop.py).

These cover the device-detection logic and the background-thread detection fix:
hid.enumerate() must not run on the Tk main thread (it can run a CFRunLoop and
let a Tk display callback re-enter Python while the GIL is held, aborting the
interpreter). Detection now runs in a worker thread and posts a ("device", …)
event that the main loop applies.
"""

import queue
import threading
import unittest
from unittest import mock

from keyboards.hhkb_studio.tools import hhkb_studio_flasher_desktop as gui


def make_hid(devices):
    class _Hid:
        def __init__(self, devs):
            self.devs = devs

        def enumerate(self, vid=0, pid=0):
            return [d for d in self.devs if d["vid"] == vid and d["pid"] == pid]

    return _Hid(devices)


def boot_dev(path="boot"):
    return {"vid": 0x04FE, "pid": 0x0016, "usage_page": 0xFF00, "usage": 1, "path": path}


def stock_dev(path="stock"):
    return {"vid": 0x04FE, "pid": 0x0016, "usage_page": 0xFF60, "usage": 0x61, "path": path}


def dmk_dev(path="dmk"):
    return {"vid": 0xCAFE, "pid": 0x4015, "usage_page": 0xFF63, "usage": 0x61, "path": path}


def make_app():
    """A FlasherApp instance without running its Tk __init__."""
    app = object.__new__(gui.FlasherApp)
    app.events = queue.Queue()
    app._last_device_state = None
    app.log = []
    app._append_log = app.log.append
    app.status_var = mock.Mock()
    app.detect_worker = None
    return app


class DetectStateTests(unittest.TestCase):
    def test_find_device_matches_identity(self):
        hid = make_hid([boot_dev(), stock_dev()])
        self.assertEqual(gui.find_device(hid, gui.BOOT_INTERFACES), ["boot"])
        self.assertEqual(gui.find_device(hid, gui.APP_INTERFACES), ["stock"])

    def test_bootloader(self):
        self.assertEqual(gui.detect_state(make_hid([boot_dev()])), ("bootloader", "boot"))

    def test_stock_app(self):
        self.assertEqual(gui.detect_state(make_hid([stock_dev()])), ("stock-app", "stock"))

    def test_stock_jis_app(self):
        device = dict(stock_dev(), pid=0x0015)
        self.assertEqual(gui.detect_state(make_hid([device])), ("stock-app", "stock"))

    def test_dmk_app(self):
        self.assertEqual(gui.detect_state(make_hid([dmk_dev()])), ("dmk-app", "dmk"))

    def test_no_device(self):
        self.assertEqual(gui.detect_state(make_hid([])), (None, None))


class DetectWorkerTests(unittest.TestCase):
    def test_posts_bootloader_event(self):
        app = make_app()
        with mock.patch.object(gui, "hid", object()), \
                mock.patch.object(gui, "detect_state", return_value=("bootloader", "b")), \
                mock.patch.object(gui, "detect_prober", return_value=None):
            gui.FlasherApp._detect_worker(app)
        self.assertEqual(app.events.get_nowait(), ("device", "bootloader"))

    def test_prober_fallback_when_no_hid_device(self):
        app = make_app()
        with mock.patch.object(gui, "hid", object()), \
                mock.patch.object(gui, "detect_state", return_value=(None, None)), \
                mock.patch.object(gui, "detect_prober", return_value="/dev/cu.prober"):
            gui.FlasherApp._detect_worker(app)
        self.assertEqual(app.events.get_nowait(), ("device", "prober"))

    def test_no_device_posts_none(self):
        app = make_app()
        with mock.patch.object(gui, "hid", object()), \
                mock.patch.object(gui, "detect_state", return_value=(None, None)), \
                mock.patch.object(gui, "detect_prober", return_value=None):
            gui.FlasherApp._detect_worker(app)
        self.assertEqual(app.events.get_nowait(), ("device", None))

    def test_detection_error_is_non_fatal(self):
        app = make_app()
        with mock.patch.object(gui, "hid", object()), \
                mock.patch.object(gui, "detect_state", side_effect=RuntimeError("boom")), \
                mock.patch.object(gui, "detect_prober", return_value=None):
            gui.FlasherApp._detect_worker(app)  # must not raise
        kinds = [app.events.get_nowait()[0] for _ in range(2)]
        self.assertEqual(kinds, ["log", "device"])


class ShowDeviceStateTests(unittest.TestCase):
    def test_updates_and_logs_on_change(self):
        app = make_app()
        gui.FlasherApp._show_device_state(app, "bootloader")
        app.status_var.set.assert_called_with("Device: PFU bootloader (ready to flash)")
        self.assertEqual(app.log, ["Detected: PFU bootloader (ready to flash)"])
        self.assertEqual(app._last_device_state, "bootloader")

    def test_same_state_does_not_relog(self):
        app = make_app()
        gui.FlasherApp._show_device_state(app, "bootloader")
        app.log.clear()
        gui.FlasherApp._show_device_state(app, "bootloader")
        self.assertEqual(app.log, [])


class StartDetectionTests(unittest.TestCase):
    def test_spawns_worker_only_once_while_alive(self):
        app = make_app()
        started = threading.Event()
        release = threading.Event()

        def blocking(self):
            started.set()
            release.wait(5)

        with mock.patch.object(gui.FlasherApp, "_detect_worker", blocking):
            gui.FlasherApp._start_detection(app)
            self.assertTrue(started.wait(5))
            first = app.detect_worker
            self.assertTrue(first.is_alive())
            # A second call while the worker is still alive must not replace it.
            gui.FlasherApp._start_detection(app)
            self.assertIs(app.detect_worker, first)
            release.set()
            first.join(timeout=5)
            self.assertFalse(first.is_alive())


class DetectionUiTests(unittest.TestCase):
    def test_refresh_enumerates_off_ui_thread_and_poll_applies_result(self):
        app = make_app()
        app.root = mock.Mock()
        ui_thread = threading.current_thread()
        enumeration_threads = []
        widget_threads = []

        def enumerate_hid(vid, pid):
            enumeration_threads.append(threading.current_thread())
            return make_hid([boot_dev()]).enumerate(vid, pid)

        app.status_var.set.side_effect = lambda _: widget_threads.append(threading.current_thread())
        hid = mock.Mock(enumerate=enumerate_hid)
        with mock.patch.object(gui, "hid", hid), mock.patch.object(gui, "detect_prober") as prober:
            app.refresh()
            app.detect_worker.join(timeout=5)
            self.assertFalse(app.detect_worker.is_alive())
            self.assertTrue(enumeration_threads)
            self.assertTrue(all(thread is app.detect_worker for thread in enumeration_threads))
            prober.assert_not_called()
            app.status_var.set.assert_not_called()

        app._poll()
        self.assertEqual(widget_threads, [ui_thread])
        self.assertEqual(app._last_device_state, "bootloader")
        app.root.after.assert_called_once_with(50, app._poll)

    def test_backup_preflight_uses_cached_state_for_mismatch(self):
        app = make_app()
        app.worker = None
        app._last_device_state = "dmk-app"
        app.dump_image = b"stock firmware"
        with mock.patch.object(gui, "hid", object()), \
                mock.patch.object(gui, "detect_state") as detect, \
                mock.patch.object(gui, "detect_prober") as prober, \
                mock.patch.object(gui, "is_stock_image", return_value=True), \
                mock.patch.object(gui, "messagebox", create=True) as dialog:
            app.dump()
        detect.assert_not_called()
        prober.assert_not_called()
        dialog.showwarning.assert_called_once()
        self.assertEqual(dialog.showwarning.call_args.args[0], "Firmware mismatch")
        dialog.askyesno.assert_not_called()


if __name__ == "__main__":
    unittest.main()
