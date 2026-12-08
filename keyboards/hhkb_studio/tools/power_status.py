#!/usr/bin/env python3
"""Read Studio sleep diagnostics and DIA settings over USB; sends GET only.

Plugging in USB wakes the keyboard. The STOP-attempt counter and last wake reason
survive that wake, but reset on reboot. A nonzero counter proves the STOP/WFI path
was reached, not a measured power reduction. Close DIA/Vial while using this tool.
"""
import argparse
import json
import time


def get(device, setting):
    request = bytes([8, 0, setting]) + bytes(29)
    device.write(bytes([0]) + request)
    deadline = time.monotonic() + 2
    while time.monotonic() < deadline:
        response = bytes(device.read(32, 200))
        if len(response) == 32 and response[:3] == request[:3]:
            return response
        if response and response[0] == 0xFF:
            raise RuntimeError('Firmware does not support this GET; use the Studio sleep build.')
    raise RuntimeError('No matching reply. Close DIA/Vial and retry with the sleep build over USB.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--serial', help='Select a USB serial when more than one Studio is connected.')
    args = parser.parse_args()
    try:
        import hid
        devices = [d for d in hid.enumerate(0xCAFE, 0)
                   if d['product_id'] in (0x4015, 0x4016)
                   and d.get('usage_page') == 0xFF60 and d.get('usage') == 0x61
                   and (args.serial is None or d.get('serial_number') == args.serial)]
        if len(devices) != 1:
            raise RuntimeError(f'Expected one Studio VIA interface over USB; found {len(devices)}.')
        device = hid.device()
        try:
            device.open_path(devices[0]['path'])
            status = get(device, 72)
            if status[3] != 1 or (status[27] & 0xF0) != 0xA0:
                raise RuntimeError('Sleep diagnostics extension is absent; flash the new sleep build.')
            settings = {name: get(device, key)[3] for name, key in
                        [('power_saving', 73), ('sleep_minutes', 74), ('matrix_wake', 75)]}
            print(json.dumps({
                'usb_serial': devices[0].get('serial_number'),
                'settings': settings,
                'selected_profile': status[7],
                'radio_state': {0: 'awake', 1: 'disconnect settling', 2: 'asleep'}.get(status[27] & 15, 'unknown'),
                'stop_permitted': bool(status[28]),
                'stop_attempts_mod_65536': int.from_bytes(status[29:31], 'little'),
                'last_stop_exit': {0: 'none', 1: 'matrix key', 2: 'USB attachment',
                                   3: 'other interrupt (BLE remains asleep)',
                                   4: 'bounded diagnostic timeout'}.get(status[31], 'unknown'),
            }, indent=2))
        finally:
            device.close()
    except (ImportError, OSError, RuntimeError) as error:
        parser.exit(1, f'Error: {error}\n')


if __name__ == '__main__':
    main()
