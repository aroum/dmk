# Build and verify HHKB Studio firmware

The default build targets ANSI PD-ID100B. A provisional JIS build targets
PD-ID120. Both use the six-row mechanical scanner, a Fn layer and three
physical mouse buttons. The center button sends
middle-click during bring-up. The PS/2 stick sends relative pointer movement.
Stock gesture strips send one scroll step per accepted movement event. The side
strips scroll vertically and the front strips scroll horizontally. Stick
initialization, touch direction and first touch after idle need hardware
validation. The USB IDs are `CAFE:4015` for ANSI and `CAFE:4016` for JIS.

Install CMake, Arm GNU Toolchain and Python 3. Use a dedicated build directory.

```sh
git submodule update --init --recursive platforms/raspberrypi/pico-sdk
./build_all.sh -b hhkb_studio --build-dir build/hhkb-studio
./build_all.sh -b hhkb_studio -d STUDIO_JIS --build-dir build/hhkb-studio-jis
```

CMake fetches the pinned STM32L4 CMSIS device package from ST on the first build.
To use an existing checkout offline, configure CMake with
`-DFETCHCONTENT_SOURCE_DIR_STUDIO_CMSIS_L4=/path/to/cmsis-device-l4`. Use the
revision pinned in `platform/platform.cmake`.

The build generates an ELF, a raw application `.bin` and a packaged `.main.bin`.
Use the packaged image for PFU HID transfers. Select the image for the board's
layout. The shared PFU boot USB identity does not identify the physical layout. Inspect it without opening any USB
device.

```sh
python3 keyboards/hhkb_studio/tools/firmup.py inspect \
    build/hhkb-studio/dmk_hhkb_studio_stm32l433.main.bin
python3 -m unittest discover -s tests/hhkb_studio
```

## Matrix wake

DMK uses its IRQ scanner on both layouts. With no debounced key held and no
transition awaiting debounce, the scanner asserts the rows and waits for a
column to go low. Eleven columns use EXTI. TIM6 samples the GPIO levels every
1 ms while waiting, covering PC0–PC3 because those EXTI lines belong to the
gesture pads on port B. Once awake, the scanner uses the 1 ms debounce cadence
on both USB and Bluetooth. Check wake and key timing for both groups on hardware.

## Bluetooth and battery operation

Studio follows the Hybrid output policy, using the Studio's stock UART radio
protocol. On USB power, USB is the default output. Selecting or pairing a BLE
profile explicitly selects Bluetooth even with a USB host connected. Link loss
keeps that output selected: keys do not fall back to the USB computer while the
Bluetooth computer reconnects. On battery, Bluetooth is always the output.

Use the remappable custom keys in VIA/Vial/DIA: BLE 1–4 selects an existing bond,
Pair 1–4 starts pairing, Next Profile advances once (4 wraps to 1), Pair Last
pairs the remembered profile, and BT/USB switches outputs. Selecting an empty
slot is ignored; use its Pair key explicitly. Pairing may replace a bond in the
selected slot, so it is not used for reconnection. The former hardcoded Fn+Q
and Fn+Control+number shortcuts are not installed.

BT/USB returns to the remembered profile. On battery it keeps Bluetooth working
and selects USB for the next cable connection. Unplugging USB requests the last
profile; plugging it in selects USB unless Bluetooth was explicitly selected
while USB-powered. Accepted profile selections are saved through the existing
Vial storage task (spare settings index 24); allow its deferred save to finish
before removing power. The default before any saved selection is profile 1.
This does not reset the keymap, change pointing-stick speed, or erase radio bonds.

The previous output receives released keyboard, consumer and mouse-button states
when changing hosts. The new link receives current held state; old pointer
movement is never replayed. Reconnection retries target the remembered bond,
leave an active pairing attempt alone, and never start pairing automatically.
Passkey digits use the stock radio command FIFO so fast/repeated digits are not
overwritten; Backspace/Delete and keypad digits are passed through too.

With no VBUS on PC5, DMK powers down the USB peripheral and HSI48 until the
cable returns. On batteries, it enables the divider while sampling PA0, then
releases it. Battery voltage is sent to the radio in centivolts. The conversion
uses the scale traced in stock code and needs comparison against a meter.
Deep stop/standby, wake sources and battery current remain to be validated
before enabling deep sleep.

The same select/pair actions are also available as remappable custom keycodes
(VIA 0x7E02..0x7E10): Select 1..4, Pair 1..4, Show Battery, Pair Last, Show
Profile, Next Profile, and a BT/USB output toggle. Power off and sleep are
reserved but not implemented because their nRF52 command bytes are not known.
Show Battery and Show Profile drive the status RGB LEDs (PA4..PA7 selects,
PA8..PA10 colors, PA14 rail gate); taking those pins makes SWCLK (PA14)
unavailable, matching the stock firmware.

## Hardware validation

Before the first DMK write, complete the recovery check in the
[implementation plan](implementation-plan.md). Confirm the board revision, a
complete backup or an independently verified recovery route, and a standalone
stock MAIN image for that board. The locally available 226,616-byte dump cannot
establish coverage of the entire flash.

The tool's `enter` subcommand requests PFU bootloader mode from stock or DMK
over vendor HID. The `flash` subcommand communicates with an already active
`04FE:0015` bootloader and sends only MAIN. It expects a standalone image with
a valid Studio suffix. The stock multi-component installer is a separate input
format. Both USB subcommands require the Python `hidapi` package.

DMK also requests the updater when Esc is held at startup, after a HardFault,
or after a watchdog reset caused by this firmware. These paths need hardware
validation. A failed application that never reaches DMK startup requires an
independent recovery route.
