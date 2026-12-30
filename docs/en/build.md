**Language / Язык:** [English](build.md) | [Русский](../ru/build.md)

**Documentation / Документация:** [Build](build.md) • [Config](config.md) • [Keycodes](keycodes.md) • [Keymap](keymap.md) • [Pins](pins.md) • [VIA/DIA/Vial](vial.md) • [DIA](dia.md) • [Modules](modules.md) • [MIDI](midi.md) • [Wizard](https://aroum.github.io/dmk/wizard/)

---

## Prerequisites

Use `HHKB_MIDI` for USB MIDI on Classic and Classic Type-S. The default Hybrid firmware has insufficient free flash. See the [HHKB build commands](../../keyboards/hhkb_pro/docs/en/midi.md) and [MIDI layer diagrams](../../keyboards/hhkb_pro/docs/en/midi.md#layout-and-controls).

Building the firmware requires the `ARM GCC` toolchain and `uv`.

### Linux (Ubuntu/Debian)

1. Install system utilities and build tools:

   ```bash
   sudo apt update
   sudo apt install -y build-essential cmake ninja-build git python3 python3-pip
   ```

2. Install ARM GCC and RISC-V GCC (for Baikal MCUs) toolchains:

   ```bash
   sudo apt install -y gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi gcc-riscv64-unknown-elf
   ```

3. Install `uv` (recommended Python package installer):

   ```bash
   curl -LsSf https://astral.sh/uv/install.sh | sh
   ```

### macOS

1. Install Homebrew (if not already installed):

   ```bash
   /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
   ```

2. Install tools and compiler toolchain:

   ```bash
   brew install cmake ninja git python
   brew tap osx-cross/arm
   brew install arm-gcc-bin
   ```

3. (Optional) Install USB flashing tools:

   ```bash
   brew install dfu-util
   brew install picotool
   brew install --cask nrfutil
   ```

4. Install `uv`:

   ```bash
   curl -LsSf https://astral.sh/uv/install.sh | sh
   ```

### Windows

1. **Using Scoop (Recommended)**:
   Open PowerShell and run:

   ```powershell
   # Install Scoop (if not installed)
   Set-ExecutionPolicy -ExecutionPolicy RemoteSigned -Scope CurrentUser
   Invoke-RestMethod -Uri https://get.scoop.sh | Invoke-Expression

   # Install required tools
   scoop install git cmake ninja python uv

   # Install ARM GCC toolchain
   scoop bucket add extras
   scoop install gcc-arm-none-eabi
   ```

2. **Using winget**:
   Open Command Prompt / PowerShell and run:

   ```cmd
   winget install Kitware.CMake
   winget install Python.Python.3
   winget install Git.Git
   winget install Ninja-build.Ninja
   ```

   For the ARM GCC toolchain, download the installer directly from [ARM Developer website](https://developer.arm.com/downloads/-/gnu-rm) and add its `bin` directory to your System PATH.
3. Install `uv`:

   ```powershell
   powershell -c "irm https://astral.sh/uv/install.ps1 | iex"
   ```

---

## Usage

To run the build, use the `build_all.sh` script (or `build_all.ps1` on Windows with PowerShell):

```bash
# Linux / macOS (bash)
./build_all.sh [FLAGS]

# Windows (PowerShell)
.\build_all.ps1 [FLAGS]
```

## Description of Arguments and Flags

### Main Parameters

- `--keyboard [NAME]` / `-b [NAME]` — Keyboard selection. `NAME` corresponds to the name of the subfolder in the `keyboards` directory.
- `--build-dir [PATH]` — Separate build directory path.
- `--platform-dir [PATH]` — External MCU platform package directory.
- `--probe [PROBE]` / `-p [PROBE]` — Debugger selection for flashing `milandr`. Default is `j-link`.
- `--mcu [MCU]` — Target microcontroller selection (`milandr`, `rp2040`, `rp2350`, `nrf52840`, `baikal`, or an external platform identifier). Default is taken from `#define MCU <mcu>` or `#define DEFAULT_MCU <mcu>` in the keyboard's `config.h`; if omitted, defaults to `milandr`. The explicit `--mcu` flag always takes highest precedence and overrides the default.
- `--memory [SIZE]` — Flash memory size selection (e.g., `256KB`, `512KB`, `2MB`, `4MB`, `16MB`). Used for boards with external flash memory.
- `--define [DEFS]` / `-d [DEFS]` — Compiler definitions, e.g., `-d LEFT, 6_COL_LAYOUT, KEEPER_KEYMAP`.
- `-m, --modules [MODS]` — Include user/external modules (semicolon-separated paths).
- `--nrf-port [PORT]` — Serial port for flashing `nrf52840` via USB (e.g., `/dev/tty.usbmodemXXX` or `auto`).
- `--uf2` — Force generate UF2 file (note: `.bin` and `.uf2` are generated automatically whenever supported by the target platform).
- `--dfu` — Force DFU mode when flashing Milandr K1986BE92FI via USB.
- `--lang [LANG]` — Set script language (`ru` or `en`).

### Combined Flags

You can combine flags (e.g., `-cf`):

- `-c`, `--clean` — Perform a "clean" build (clear temporary files).
- `-f`, `--flash` — Flash via external debugger.
- `-u`, `--usb-flash` — Flash via USB (for RP2040/RP2350, nRF52, Milandr, and Baikal).
- `-h`, `--help` — Show help.

## Flashing Methods & Tools

You can flash the target microcontroller using different methods depending on your platform and hardware debugger availability:

### 1. UF2 Flashing (Drag-and-Drop Mass Storage)

For development boards with UF2 bootloaders (RP2040, RP2350, nRF52840, Baikal BE-U1000, Milandr K1986BE92FI):

1. Hold the `BOOTSEL` / `RESET` button while connecting USB (or double-press Reset / trigger `K_BOOT` key in keymap) to enter bootloader mode. The board will mount as a USB flash drive (`RPI-RP2`, `NICENANO`, `BAIKAL_LI`, `K1986VE92FI`, etc.).
2. Drag and drop the generated `.uf2` file from the `build/` directory onto the drive. The board will flash and reboot automatically.

### 2. Automated USB Flashing Tools (`-u`, `--usb-flash`)

- **RP2040 / RP2350**: [`picotool`](https://github.com/raspberrypi/picotool) — Automated USB bootloader flashing.
  - macOS: `brew install picotool`
- **nRF52840**: [`nrfutil`](https://pypi.org/project/nrfutil/) / `adafruit-nrfutil` — Flashing via Adafruit DFU bootloader.
  - macOS: `brew install --cask nrfutil`
  - Linux / Windows: `pip install nrfutil` / `pip install adafruit-nrfutil`
- **Milandr K1986BE92FI**:
  - **UF2 Mode (default)**: Automated `.uf2` copy to mounted drive `K1986VE92FI` using [K1986BE92FI-uf2-bootloader](https://github.com/aroum/K1986BE92FI-uf2-bootloader).
  - **DFU Mode (`--dfu`)**: [`dfu-util`](http://dfu-util.sourceforge.net/) — Flashing with legacy [K1986BE92FI-dfu-bootloader](https://github.com/aroum/K1986BE92FI-dfu-bootloader).
    - macOS: `brew install dfu-util`
    - Linux: `sudo apt install dfu-util`
- **Baikal BE-U1000**: Automated `.uf2` copy to mounted drive `BAIKAL_LI` using [baikal-uf2-bootloader](https://github.com/aroum/baikal-uf2-bootloader).

### 3. External Debugger Flashing (`-f`, `--flash`)

- **[OpenOCD](https://openocd.org/)**: Used for direct SWD/JTAG flashing (J-Link, ST-Link, CMSIS-DAP). Supports Milandr, RP2040, nRF52840, and Baikal.

Install OpenOCD via your package manager:

- **macOS (Homebrew)**: `brew install open-ocd`
- **Debian / Ubuntu**: `sudo apt install openocd`
- **Fedora**: `sudo dnf install openocd`
- **Windows (MSYS2)**: `pacman -S mingw-w64-x86_64-openocd`

Utility Links:

- **picotool (RP2040/RP2350)**: <https://github.com/raspberrypi/picotool>
- **nrfutil (nRF52840)**: <https://pypi.org/project/nrfutil/>
- **dfu-util (USB DFU)**: <http://dfu-util.sourceforge.net/>
- **OpenOCD (SWD/JTAG)**: <https://openocd.org/>
- **Milandr UF2 Bootloader**: <https://github.com/aroum/K1986BE92FI-uf2-bootloader>
- **Milandr DFU Bootloader**: <https://github.com/aroum/K1986BE92FI-dfu-bootloader>
- **Baikal UF2 Bootloader**: <https://github.com/aroum/baikal-uf2-bootloader>

## Usage Examples

### Milandr

**Full build with flashing via debugger and clean for a split keyboard:**

```bash
./build_all.sh -b corne -d LEFT -cf
./build_all.sh -b corne -d RIGHT -cf
```

**Clean build and flash via USB UF2 (default):**

```bash
./build_all.sh -b corne -d LEFT -cu
```

**Clean build and flash via legacy USB DFU:**

```bash
./build_all.sh -b corne -d LEFT -cu --dfu
```

### Raspberry Pi (RP2040/RP2350)

**Build with UF2 generation:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040
```

**Clean build and flash via USB:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040 -cu
```

**Clean build, UF2 and USB flash at the same time:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040 -cu --uf2
```

**Clean build specifying memory size:**

```bash
./build_all.sh -b pncateho --uf2 --mcu rp2040 -cf --memory 512KB
```

### Baikal BE-U1000

**Clean build with USB 2.0 High Speed (480 Mbps, 8 kHz polling rate) and flash via USB (UF2):**

```bash
./build_all.sh -b kabarga --mcu baikal -d CE,HIGH_SPEED_USB -cu --uf2
```

The Baikal BE-U1000 microcontroller features an integrated USB 2.0 High Speed PHY. When providing the `-d HIGH_SPEED_USB` flag, USB HID polling operates at the maximum frequency of **8 kHz (125 µs interval)**.

Flashing the board is performed by copying the generated `.uf2` file to the mounted `BAIKAL_LI` storage drive (or automated using the `-u` flag). To enter bootloader mode, double-click Reset, hold Boot during reset, or trigger the `K_BOOT` key in the keymap.

## Automated Build in Custom Repository (GitHub Actions)

You can maintain your custom keyboard configurations and external modules in a standalone repository (e.g. `my-dmk-config`) and automatically build firmware binaries on every `git push` via GitHub Actions without forking the DMK core codebase.

### Repository Directory Structure

```text
my-dmk-config/
├── .github/
│   └── workflows/
│       └── build.yml       # GitHub Actions workflow file
├── keyboards/
│   ├── corne/              # Keyboard directory (contains config.h)
│   │   ├── config.h
│   │   └── vial.json       # (Optional)
│   └── magneteno/
│       ├── config.h
│       └── modules/
│           ├── matrix_magneteno/
│           │   ├── module.cmake
│           │   └── matrix_magneteno.c
│           └── hall_calibration/
│               ├── module.cmake
│               └── hall_calibration.c
└── modules/                # (Optional) Custom external modules
    └── custom_display/
        ├── module.cmake
        └── custom_display.c
```

### Workflow File Example (`.github/workflows/build.yml`)

The build leverages `-DKEYBOARD_DIR` (points directly to the keyboard source directory) and `-DDMK_MODULES` (list of enabled modules):

```yaml
name: Build DMK Firmware

on:
  push:
    branches: [ main, master ]
  pull_request:
    branches: [ main, master ]
  workflow_dispatch:

jobs:
  build:
    name: Build ${{ matrix.keyboard }} (${{ matrix.mcu }} ${{ matrix.side }})
    runs-on: ubuntu-latest
    strategy:
      fail-fast: false
      matrix:
        include:
          - keyboard: corne
            mcu: rp2040
            side: left
            modules: ""
          - keyboard: corne
            mcu: rp2040
            side: right
            modules: ""
          - keyboard: magneteno
            mcu: rp2350
            side: ""
            modules: "keyboards/magneteno/modules/hall_calibration;tests/modules/sharp_memory_lcd"

    steps:
      - name: Checkout User Config Repo
        uses: actions/checkout@v4
        with:
          path: config

      - name: Checkout DMK Firmware Core
        uses: actions/checkout@v4
        with:
          repository: aroum/dmk
          submodules: recursive
          path: dmk

      - name: Install Toolchain and Dependencies
        run: |
          sudo apt-get update
          sudo apt-get install -y build-essential cmake ninja-build gcc-arm-none-eabi libnewlib-arm-none-eabi

      - name: Install uv
        uses: astral-sh/setup-uv@v5

      - name: Build Firmware
        run: |
          EXTRA_ARGS=""
          if [ -n "${{ matrix.side }}" ]; then
            EXTRA_ARGS="$EXTRA_ARGS -DSIDE=${{ matrix.side }} -DDEFINE=${{ matrix.side }}"
          fi
          if [ -n "${{ matrix.modules }}" ]; then
            EXTRA_ARGS="$EXTRA_ARGS -DDMK_MODULES=${{ matrix.modules }}"
          fi

          cmake -B build -S dmk \
            -DKEYBOARD_DIR="$GITHUB_WORKSPACE/config/keyboards/${{ matrix.keyboard }}" \
            -DMCU=${{ matrix.mcu }} \
            $EXTRA_ARGS

          cmake --build build -j$(nproc)

      - name: Upload Artifacts
        uses: actions/upload-artifact@v4
        with:
          name: firmware-${{ matrix.keyboard }}-${{ matrix.mcu }}${{ matrix.side && format('-{0}', matrix.side) || '' }}
          path: |
            build/dmk_*.bin
            build/dmk_*.hex
            build/dmk_*.uf2
          if-no-files-found: error
```

> [!TIP]
> If a keyboard declares a default microcontroller in its `config.h` (e.g., `#define MCU rp2040`), passing `-DMCU` to CMake is optional — CMake will automatically detect and configure the target MCU.

### Building from a Custom DMK Branch (e.g., `dev`)

By default, `actions/checkout` pulls the default branch of the DMK repository (`main`). To build firmware against a specific development branch (such as `dev`) or a specific commit hash:

1. **Static branch pinning**: Add the `ref: dev` property to the DMK checkout step:
   ```yaml
   - name: Checkout DMK Firmware Core
     uses: actions/checkout@v4
     with:
       repository: aroum/dmk
       ref: dev # Branch, tag, or commit SHA
       submodules: recursive
       path: dmk
   ```

2. **Interactive selection via GitHub UI (`workflow_dispatch`)**:
   Enables selecting the target DMK branch manually when triggering **Run workflow** in GitHub Actions:
   ```yaml
   on:
     push:
       branches: [ main, master ]
     pull_request:
       branches: [ main, master ]
     workflow_dispatch:
       inputs:
         dmk_ref:
           description: 'DMK branch, tag, or commit SHA (default: dev)'
           required: true
           default: 'dev'
           type: string
   ```
   And reference the input in the `actions/checkout` step:
   ```yaml
   - name: Checkout DMK Firmware Core
     uses: actions/checkout@v4
     with:
       repository: aroum/dmk
       ref: ${{ github.event.inputs.dmk_ref || 'dev' }}
       submodules: recursive
       path: dmk
   ```

A reference template repository is available at `https://github.com/aroum/dmk-config-template`.

## Unified uv Environment

All tools (`tools/nrfutil`, `tools/uf2`) share a single unified environment defined in the root `pyproject.toml` file.

To synchronize dependencies, run:

```bash
uv sync
```

This creates a single `.venv` folder in the project root. The build scripts (`build_all.sh` and `build_all.ps1`) automatically call `uv run --project . ...` using this root environment.

## Automatic Port Detection for nice!nano

When flashing nRF52840, you can specify `--nrf-port auto` to automatically detect and select the serial port containing `nice!nano` in its description/name. If the device is not found, the script will fall back to listing all available ports for interactive selection.

```bash
./build_all.sh -b kabarga --mcu nrf52840 -cu --nrf-port auto
```

---

## Firmware Versioning (CalVer)

DMK uses Calendar Versioning (CalVer) in `YY.MM.DD` format (e.g., `26.11.15`).

The version string `DMK_FW_VERSION` is embedded directly into the binary firmware image by CMake at compile time:

- **Release Builds (git tags):** When HEAD matches a git release tag (e.g., `git describe --tags --exact-match`), that tag is used directly (e.g., `26.11.15`).
- **Development / Nightly Builds:** If HEAD is not an exact tag, the version is automatically composed from the latest commit date and 7-character short commit hash: `YY.MM.DD-<hash>` (e.g., `26.11.15-b8c21fe`).
- **CI / Environment Overrides:** You can manually specify a version by setting the `DMK_FW_VERSION` environment variable or CMake variable before building:
  ```bash
  cmake -B build -DKEYBOARD=hhkb_pro -DDMK_FW_VERSION="26.11.15"
  ```
- **Runtime Exposure:** The version is exposed via:
  1. USB Device Serial Number descriptor for VIA v3 builds (visible in OS device trees and browser HID dialogs).
  2. VIA v3 Custom Value Protocol (Channel 0, ID 28) displayed in the VIA **Debug** menu.
