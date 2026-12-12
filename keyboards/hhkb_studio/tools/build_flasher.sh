#!/usr/bin/env bash
# Build the self-contained HHKB Studio flasher GUI (Python + hidapi + Tcl/Tk
# bundled, so the user only downloads and double-clicks the result — no Python
# or dependencies required on the target machine).
#
# Requirements on the BUILD machine:
#   - a Python 3 with Tkinter backed by a real Tcl/Tk. On macOS install it with:
#         brew install python-tk     # then use /opt/homebrew/bin/python3
#   - PyInstaller builds are per-OS: run this on macOS for the .app and on
#     Windows for the .exe.
#
# Usage:
#   ./build_flasher.sh            # uses `python3` from PATH
#   PYTHON=/opt/homebrew/bin/python3 ./build_flasher.sh
set -euo pipefail
cd "$(dirname "$0")"

PYTHON=${PYTHON:-python3}
VENV_DIR=${VENV_DIR:-.flasher-build-venv}

if [ ! -x "$VENV_DIR/bin/python" ]; then
  echo "Creating build venv at $VENV_DIR (using $PYTHON)…"
  "$PYTHON" -m venv "$VENV_DIR"
  "$VENV_DIR/bin/pip" install --quiet --upgrade pip
  "$VENV_DIR/bin/pip" install --quiet hidapi pyserial pyinstaller
fi

"$VENV_DIR/bin/python" -c "import tkinter" \
  || { echo "error: this Python has no Tkinter (Tcl/Tk). Install python-tk first." >&2; exit 1; }

"$VENV_DIR/bin/pyinstaller" --noconfirm hhkb_studio_flasher_desktop.spec

echo
echo "Build complete."
echo "  macOS:     dist/HHKB Studio Flasher.app"
echo "  Windows:   dist/HHKB Studio Flasher/HHKB Studio Flasher.exe"
echo "  Linux:     dist/HHKB Studio Flasher/HHKB Studio Flasher"
