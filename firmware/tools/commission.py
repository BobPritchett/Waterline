"""Private PC-side enrollment and verification. Never echoes a network or panel value."""
from pathlib import Path
import getpass
import hashlib
import json
import sys
import time
import serial
from serial.tools import list_ports

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from intellicenter import Reader, load_panels
from water import number

KEYS = {'PANEL': ('PANID', 'SNAME'), 'BODY': ('sub', 'FILTER', 'SNAME'),
        'CIRCUIT': ('sub', 'SNAME')}


def identity(devices):
    rows = []
    for obj in devices:
        kind = obj['kind']
        if kind in KEYS:
            fields = [kind, obj['id'], *(obj.get(k, '') for k in KEYS[kind])]
            if any(ord(c) < 32 for value in fields for c in value):
                raise ValueError
            rows.append('\t'.join(fields) + '\n')
    return hashlib.sha256(''.join(sorted(rows)).encode()).hexdigest()


def fixed_zone(seconds_west):
    # POSIX offsets use the opposite sign from the conventional UTC offset.
    hours, remainder = divmod(abs(seconds_west), 3600)
    minutes, seconds = divmod(remainder, 60)
    if seconds or hours > 24:
        raise ValueError('Unsupported local offset')
    return 'LOC' + ('-' if seconds_west < 0 else '') + str(hours) + (f':{minutes:02d}' if minutes else '')


def observation(devices):
    def dec(val):
        value = number(val)
        return -9999 if value is None else round(10 * value)
    air = next((d.get('PROBE') for d in devices if d['kind'] == 'SENSE'
                and d['sub'] == 'AIR' and d.get('STATUS') == 'OK'), None)
    data = [identity(devices), dec(air)]
    for mode in ('POOL', 'SPA'):
        body, = [o for o in devices if o['kind'] == 'BODY' and o['sub'] == mode]
        on = body['STATUS'] == 'ON'
        mode_code = str(body.get('HTMODE', ''))
        heat_mode = int(mode_code) if len(mode_code) == 1 and '0' <= mode_code <= '9' else -1
        data.extend((int(on), dec(body.get('TEMP') if on else None),
                     dec(body.get('LOTMP')), heat_mode))
    return hashlib.sha256(','.join(map(str, data)).encode()).hexdigest()


def layout(devices, role):
    pool, spa = [next(o for o in devices if o['kind'] == 'BODY' and o['sub'] == mode)
                 for mode in ('POOL', 'SPA')]
    a, b = pool['SNAME'].lower(), spa['SNAME'].lower()
    return ('filt' in a and 'therap' in b) if role else ('pool' in a and 'spa' in b)


def wait_for(port, prefix, seconds=8):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        line = port.readline().strip()
        if line.startswith(prefix):
            return line.decode('ascii')
    raise TimeoutError


def main():
    if len(sys.argv) != 3 or sys.argv[2] not in ('setup', 'compare'):
        sys.exit('Usage: python firmware/tools/commission.py COMx setup|compare')
    name, op = sys.argv[1:]
    device, = [p for p in list_ports.comports() if p.device == name]
    if (device.vid, device.pid) != (0x303A, 0x1001):
        sys.exit('Unexpected USB device')
    panels = load_panels()
    readings = [Reader(panel).snapshot() for panel in panels]
    ids = list(map(identity, readings))
    if ids[0] == ids[1] or not all(layout(d, i) for i, d in enumerate(readings)):
        sys.exit('Uncertain role mapping. Check both layouts before enrollment.')
    link = serial.Serial(None, 115200, timeout=.4, write_timeout=3)
    link.dtr, link.rts, link.port = True, False, name
    with link as port:
        port.reset_input_buffer()
        port.write(b'STATUS\n')
        status = wait_for(port, b'WL WL-')
        if op == 'compare':
            end = time.monotonic() + 40
            delayed = False
            while 'panels=0,0' not in status:
                if time.monotonic() > end:
                    sys.exit('Waiting for both verified panels timed out.')
                delayed = True
                status = wait_for(port, b'WL WL-')
            if delayed:
                readings = [Reader(panel).snapshot() for panel in panels]
                if list(map(identity, readings)) != ids:
                    sys.exit('Controller layout changed while waiting.')
            port.write(b'COMPARE\n')
            for i in range(2):
                expected = observation(readings[i])
                got = wait_for(port, f'MATCH {i} '.encode()).split()[-1]
                print(('Master Spa' if i else 'Shared'), 'match' if got == expected else 'different')
            return
        if 'setup=1' not in status:
            sys.exit('Select Wi-Fi setup on the knob first.')
        if not sys.stdin.isatty():
            sys.exit('Use a local interactive terminal.')
        ssid = getpass.getpass('Network (hidden): ')
        key = getpass.getpass('Password (hidden): ')
        if not 1 <= len(ssid.encode()) <= 32 or not 8 <= len(key.encode()) <= 63:
            sys.exit('Invalid input length.')
        payload = dict(ip=[p.host for p in panels], id=ids, ssid=ssid, key=key,
                       zone=fixed_zone(time.timezone))
        port.write(b'SETUP ' + json.dumps(payload, separators=(',', ':')).encode() + b'\n')
        if wait_for(port, b'WL setup ') != 'WL setup queued':
            sys.exit('Setup request refused. Check the knob and retry.')
        end = time.monotonic() + 90
        while time.monotonic() < end:
            status = wait_for(port, b'WL WL-')
            if 'usbResult=2' in status:
                sys.exit('Setup failed or cancelled. No new configuration saved.')
            if 'usbResult=1' in status and 'ip=1' in status and 'setup=0' in status:
                print('Network and equipment verified. Configuration saved.')
                return
        sys.exit('No successful association reported.')


if __name__ == '__main__':
    try:
        main()
    except Exception as exc:
        sys.exit('Commissioning stopped (' + type(exc).__name__ + '). Check USB, Wi-Fi and panel access.')
