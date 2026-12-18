**Language:** [English](debug.md) | [Русский](../ru/debug.md)

**Documentation:** [Install](install.md) • [Models](models.md) • [Hardware](hw.md) • [Build](build.md) • [Config](config.md) • [VIA/DIA](via.md) • [Debug](debug.md) • [Backup & restore](backup-restore.md)

# Debug & Diagnostics

## VIA and DIA

Connect over USB with DIP 1 OFF. Load the Studio `via.json` if the layout is missing. Under **Studio → Debug**, read the firmware version and digital matrix scan rate. The idle rate can be zero because switch interrupts wake the scanner. **Studio → Bluetooth** shows the current USB/BLE connection state. Use **Key Tester** to reproduce key input issues and the **Studio** menu to inspect pointer, gesture and power settings. Include the firmware version, physical layout, settings and connection mode when reporting a problem.

## USB and Bluetooth diagnostics

For radio and sleep investigation, use the diagnostic build and read-only VIA status described in [Power saving](power-saving.md). DIA's **Console** can display HID logs when the connected firmware exposes a console interface. Check [Installation troubleshooting](install.md#troubleshooting) if VIA cannot connect.
