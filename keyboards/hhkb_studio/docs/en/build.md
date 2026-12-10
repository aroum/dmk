**Language:** [English](build.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Build

Run builds from the repository root. DMK supports building for HHKB Studio ANSI (`PD-ID100B`) and provisional JIS (`PD-ID120`).

## Compiler Version

Install CMake, Arm GNU Toolchain, and Python 3. Use a dedicated build directory.

## Build Commands

```sh
git submodule update --init --recursive platforms/raspberrypi/pico-sdk
./build_all.sh -b hhkb_studio --build-dir build/hhkb-studio
./build_all.sh -b hhkb_studio -d STUDIO_JIS --build-dir build/hhkb-studio-jis
```

CMake fetches the pinned STM32L4 CMSIS device package from ST on the first build. To use an existing checkout offline, configure CMake with `-DFETCHCONTENT_SOURCE_DIR_STUDIO_CMSIS_L4=/path/to/cmsis-device-l4` using the revision pinned in `platform/platform.cmake`.

The build generates an ELF, a raw application `.bin`, and a packaged `.main.bin`. Use the packaged image for PFU HID transfers.

## Build Verification

Inspect the packaged image without opening any USB device and run the host unit tests:

```sh
python3 keyboards/hhkb_studio/tools/firmup.py inspect \
    build/hhkb-studio/dmk_hhkb_studio_stm32l433.main.bin
python3 -m unittest discover -s tests/hhkb_studio
```

## Generating VIA/DIA and Vial Layouts

`keyboards/hhkb_studio/via.json` and `keyboards/hhkb_studio/vial.json` provide the VIA/DIA and Vial definitions.

## Building the desktop flasher

```sh
keyboards/hhkb_studio/tools/build_flasher.sh
```

Builds a self-contained flasher (PyInstaller bundles Python, hidapi and Tk, so end users install nothing). On macOS it needs a Tk-capable Python (`brew install python-tk`). PyInstaller builds are per-OS: run it on macOS for the `.app` and on Windows for the `.exe`. Output lands in `keyboards/hhkb_studio/tools/dist/`.

## GitHub Actions and Releases
