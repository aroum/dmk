**Language:** [English](config.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Configuration

## Build Defines

### Model and Layout

| Flag         | Purpose                                                                          |
| ------------ | -------------------------------------------------------------------------------- |
| *(default)*  | HHKB Studio ANSI (`PD-ID100B`, USB ID `CAFE:4015`)                               |
| `STUDIO_JIS` | Provisional HHKB Studio JIS (`PD-ID120`, USB ID `CAFE:4016`)                     |

## Matrix Wake

DMK uses its IRQ scanner on both layouts. With no debounced key held and no transition awaiting debounce, the scanner asserts the rows and waits for a column to go low. Eleven columns use EXTI. `TIM6` samples the GPIO levels every 1 ms while waiting, covering `PC0–PC3` because those EXTI lines belong to the gesture pads on port B. Once awake, the scanner uses the 1 ms debounce cadence on both USB and Bluetooth. Check wake and key timing for both groups on hardware.

## Bluetooth and Battery Operation

Studio follows the Hybrid output policy, using the Studio's stock UART radio protocol:

- **Output routing:** on USB power, USB is the default output. Selecting or pairing a BLE profile explicitly selects Bluetooth even with a USB host connected. Link loss keeps that output selected (keys do not fall back to USB while Bluetooth reconnects). On battery, Bluetooth is always the output.
- **Host switching:** `BT/USB` returns to the remembered profile; on battery it keeps Bluetooth active and selects USB for the next cable connection. Unplugging USB requests the last profile; plugging it in selects USB unless Bluetooth was explicitly selected while USB-powered. Accepted profile selections are saved through the Vial storage task (spare settings index 24); allow its deferred save to finish before removing power. Default before any saved selection is profile 1. This does not reset the keymap, change pointing-stick speed, or erase radio bonds.
- **State cleanup & passkeys:** the previous output receives released keyboard, consumer, and mouse-button states when changing hosts. The new link receives current held state; old pointer movement is never replayed. Reconnection retries target the remembered bond, leave active pairing alone, and never auto-pair. Passkey digits use the stock radio command FIFO (including Backspace/Delete and keypad digits).
- **VBUS and battery sensing:** with no VBUS on `PC5`, DMK powers down the USB peripheral and `HSI48` until the cable returns. On batteries, it enables the divider while sampling `PA0`, then releases it. Battery voltage is sent to the radio in centivolts (scale traced in stock code; needs comparison against a meter). Deep stop/standby, wake sources, and battery current remain to be validated before enabling deep sleep.

## Flash and RAM Usage

## EEPROM Storage
