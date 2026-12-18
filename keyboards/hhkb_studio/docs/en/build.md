**Language:** [English](build.md) | [Русский](../ru/build.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Build

Run builds from the repository root. DMK supports building for HHKB Studio ANSI (`PD-ID100B`) and provisional JIS (`PD-ID120`).

## Compiler Version

Install CMake, Arm GNU Toolchain, Python 3, and uv. The build uses uv to generate the Vial layout header. Use a dedicated build directory.

## Build Commands

```sh
git submodule update --init --recursive platforms/raspberrypi/pico-sdk
./build_all.sh -b hhkb_studio --build-dir build/hhkb-studio
./build_all.sh -b hhkb_studio -d STUDIO_JIS --build-dir build/hhkb-studio-jis
```

CMake fetches the pinned STM32L4 CMSIS device package from ST on the first build. To use an existing checkout offline, configure CMake with `-DFETCHCONTENT_SOURCE_DIR_STUDIO_CMSIS_L4=/path/to/cmsis-device-l4` using the revision pinned in `platform/platform.cmake`.

The build generates an ELF, a raw application `.bin`, and a packaged `.main.bin`. Use the packaged image for PFU HID transfers.

## Optional 80 MHz clock

The default system clock is 40 MHz. To build ANSI at 80 MHz:

```sh
./build_all.sh -b hhkb_studio -d STUDIO_CLOCK_80MHZ --build-dir build/hhkb-studio-80mhz
```

The clock flag is independent of autocomplete. Pass `-d STUDIO_CLOCK_80MHZ,STUDIO_AUTOCOMPLETE` to enable both.

## Experimental English autocomplete

Build ANSI with `-d STUDIO_AUTOCOMPLETE`, or JIS with `-d STUDIO_JIS,STUDIO_AUTOCOMPLETE`. Use a separate build directory for each. The flag includes the model and exposes the toggle in VIA/DIA. See the [autocomplete settings](via.md#english-autocomplete-on-tab).

## Autocomplete licenses

- The inference engine is from [Halo](https://github.com/narasim-teja/halo/tree/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware/engine) and uses the [Halo License](../../platform/completion/LICENSE), which supplements Apache 2.0.
- The packed [keyboard-36kb model weights](https://huggingface.co/makes-sense/keyboard-36kb/tree/f0d393261beae7d8d9214c6830b83f1c7a862eb0/packed) use [Apache 2.0](../../platform/completion/APACHE-2.0.txt).
- The DMK firmware adapter uses the repository's [MIT License](../../../../LICENSE).

Include both the Halo License and the Apache 2.0 text when distributing an autocomplete-enabled firmware image.

## Build Verification

Inspect the packaged image without opening any USB device and run the host unit tests:

```sh
python3 keyboards/hhkb_studio/tools/firmup.py inspect \
    build/hhkb-studio/dmk_hhkb_studio_stm32l433.main.bin
python3 -m unittest discover -s tests/hhkb_studio
```

## Generating VIA/DIA and Vial Layouts

Use the same `keyboards/hhkb_studio/via.json` for ANSI and JIS in VIA/DIA. Each build generates `vial.json` from this file and embeds it in the firmware, including the menus and custom keycodes used by DIA. The `STUDIO_JIS` flag selects the physical matrix and the JIS layout option. Vial reads the embedded definition from the keyboard.

## Building the desktop flasher

```sh
keyboards/hhkb_studio/tools/build_flasher.sh
```

Builds a self-contained flasher (PyInstaller bundles Python, hidapi and Tk, so end users install nothing). On macOS it needs a Tk-capable Python (`brew install python-tk`). PyInstaller builds are per-OS. On Windows, from `keyboards/hhkb_studio/tools`, install the build dependencies with `python -m pip install hidapi pyserial pyinstaller` and run `python -m PyInstaller --noconfirm hhkb_studio_flasher_desktop.spec`. Output lands in `keyboards/hhkb_studio/tools/dist/`.

## GitHub Actions and Releases

Open [Build Firmware](https://github.com/aroum/dmk/actions/workflows/build_test.yml), select a completed run, and download the **hhkb-studio-flasher-desktop** artifact for your OS. Extract the artifact, then extract its `.tar.gz` to retain the bundled files and executable permissions. Open `HHKB Studio Flasher.app` on macOS or launch the executable inside the `HHKB Studio Flasher` directory on Windows or Linux. Keep that directory intact.

The same workflow builds and verifies the **dmk-hhkb-studio-ansi** and **dmk-hhkb-studio-jis** artifacts. Each contains a packaged `.main.bin` for its layout. The build uses open-source dependencies and needs no stock PFU firmware image.

Check [GitHub Releases](https://github.com/aroum/dmk/releases) for published releases. For CI builds, download the firmware artifact matching your layout and the flasher artifact matching your OS separately.
