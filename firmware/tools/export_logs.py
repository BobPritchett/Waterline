"""Read-only Waterline USB export to Git-ignored local/. Never prints raw input."""
from datetime import datetime, timezone
from pathlib import Path
import re
import sys
import time

import serial
from serial.tools import list_ports

BASE = Path(__file__).resolve().parents[2] / 'local'
HEADERS = {
    'events': 'sequence,utc_seconds,uptime_seconds,event,role,a,b,c',
    'history': 'utc_minute,mode,water_f,air_f,target_f,demand',
}
NUM = rb'(?:-?\d{1,4}\.\d)?'
SCHEMA = {
    'events': re.compile(rb'\d{1,10},\d{1,10},\d{1,10},(?:boot|link|poll|command|result|jets|body|memory|clock|refused|dropped),-?\d,-?\d{1,10},-?\d{1,10},-?\d{1,6}'),
    'history': re.compile(rb'\d{1,10},(?:pool|spa|filtration|therapy),' + (NUM + b',') * 3 + rb'[01]?'),
}


def frames(link):
    # Serial.readline on Windows can do one kernel read per byte. Drain queued
    # USB data in blocks, retaining a split line across timeout boundaries.
    pending = bytearray()
    while True:
        part = link.read(min(16384, link.in_waiting or 1))
        if not part:
            yield b''
            continue
        pending.extend(part)
        lines = pending.split(b'\n')
        pending = lines.pop()
        if len(pending) > 512:
            raise ValueError('Invalid USB frame length.')
        for line in lines:
            yield bytes(line).strip()


def download(link, name, out):
    marker = b'WL EXPORT ' + name.upper().encode('ascii')
    link.reset_input_buffer()
    link.write(b'EXPORT ' + name.upper().encode('ascii') + b'\n')
    started = False
    count = prior = 0
    out.write(HEADERS[name] + '\n')
    deadline = time.monotonic() + 8
    incoming = frames(link)
    while time.monotonic() < deadline:
        line = next(incoming)
        if not line:
            continue
        if line == b'WL EXPORT ABORT':
            raise ValueError('Export unavailable during setup, journal wrap or interrupted transfers.')
        if not started:
            started = line == marker
            continue
        if line == b'WL END %d' % count:
            return count
        if not line.startswith(b'WL ROW ') or not SCHEMA[name].fullmatch(line[7:]):
            raise ValueError(f'Unexpected or incomplete response after {count} rows.')
        key = int(line[7:].split(b',', 1)[0])
        if key < prior or (name == 'events' and key == prior) or count >= 4 * 65536:
            raise ValueError('Export out of order or too large.')
        prior = key
        out.write(line[7:].decode('ascii') + '\n')
        deadline = time.monotonic() + 8
        count += 1
    raise ValueError('Export timed out.')


def main():
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] not in HEADERS):
        sys.exit('Usage: python firmware/tools/export_logs.py COMx [events|history]')
    port = sys.argv[1]
    if not any(p.device == port and (p.vid, p.pid) == (0x303A, 0x1001) for p in list_ports.comports()):
        sys.exit('Expected the identified rotary USB port.')
    link = serial.Serial(None, 115200, timeout=1, write_timeout=2)
    link.dtr, link.rts, link.port = True, False, port
    with link:
        link.reset_input_buffer()
        link.write(b'STATUS\n')
        incoming = frames(link)
        if not any(next(incoming).startswith(b'WL WL-') for _ in range(6)):
            sys.exit('Waterline did not respond.')
        stamp = datetime.now(timezone.utc).strftime('%Y%m%dT%H%M%S%fZ')
        BASE.mkdir(exist_ok=True)
        for name in sys.argv[2:] or HEADERS:
            path = BASE / f'waterline-{name}-{stamp}.csv'
            partial = path.with_suffix('.partial')
            try:
                with partial.open('x', encoding='ascii', newline='') as out:
                    count = download(link, name, out)
                partial.rename(path)
            except (OSError, ValueError) as error:
                sys.exit(f'Incomplete {name} export. {error}')
            print(f'{count} {name} rows in local/{path.name}', flush=True)


if __name__ == '__main__':
    main()
