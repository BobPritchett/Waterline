"""Offline Waterline installer. Use the matching release ZIP and INSTALL.md."""
import argparse
import contextlib
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import time

ROOT = Path(__file__).resolve().parent
MODEL = 'DHE38128D'
APP = 0x10000
SLOT = 0x600000
SIZE = 0x1000000
FIRST = {'bootloader.bin': 0, 'partitions.bin': 0x8000, 'boot_app0.bin': 0xe000,
         'diagnostic.bin': APP}
UPDATE = {'waterline.bin': APP}
CHUNK = 65536


def require(ok, message):
    if not ok:
        raise ValueError(message)


def partition_table(legacy=False):
    entries = [(1, 2, 0x9000, 0x5000, b'nvs'), (1, 0, 0xe000, 0x2000, b'otadata'),
               (0, 16, APP, SLOT, b'app0'), (1, 64, 0xc00000, 0x200000, b'waterlog')]
    if not legacy:
        entries.append((1, 65, 0xe00000, 0x100000, b'wlevents'))
    data = b''.join(struct.pack('<HBBII16sI', 0x50aa, *e, 0) for e in entries)
    return (data + b'\xeb\xeb' + b'\xff'*14 + hashlib.md5(data).digest()).ljust(3072, b'\xff')


def load(root=ROOT):
    manifest = json.loads((root / 'manifest.json').read_text(encoding='utf8'))
    kind, version = manifest['kind'], manifest['version']
    require(kind in ('first-install', 'update') and manifest['model'] == MODEL and
            re.fullmatch(r'WL-\d+\.\d+\.\d+-r\d+', version), 'Unexpected release.')
    names = UPDATE if kind == 'update' else FIRST | UPDATE
    require(set(manifest['sha256']) == set(names), 'Incorrect file list.')
    images = {}
    for name in names:
        data = (root / name).read_bytes()
        require(hashlib.sha256(data).hexdigest() == manifest['sha256'][name],
                'Checksum failed for ' + name)
        if name == 'partitions.bin':
            require(data == partition_table(), 'Unsupported partition map.')
        elif name == 'boot_app0.bin':
            require(len(data) == 8192, 'Invalid OTA metadata.')
        else:
            limit = 0x8000 if name == 'bootloader.bin' else SLOT
            require(256 < len(data) <= limit and data[0] == 0xe9 and data[12:14] == b'\x09\x00'
                    and data[2:4] == b'\x02\x4f' and data[23] == 1 and
                    hashlib.sha256(data[:-32]).digest() == data[-32:], 'Invalid ESP32-S3 image.')
        images[name] = data
    require(version.encode() in images['waterline.bin'], 'Build ID mismatch.')
    if kind == 'first-install':
        require(b'WL CHECK' in images['diagnostic.bin'], 'Diagnostic missing.')
    return kind, version, images


def identify(port, previous=None):
    from serial.tools import list_ports
    matches = [p for p in list_ports.comports() if p.device == port]
    require(len(matches) == 1, 'Identify the knob port again.')
    p = matches[0]
    require((p.vid, p.pid) == (0x303a, 0x1001) and p.serial_number,
            'Expected a native ESP32-S3 USB connection.')
    identity = p.serial_number.replace(':', '').lower()
    require(re.fullmatch('[a-f0-9]{12}', identity) and (not previous or identity == previous),
            'Device identity changed.')
    return identity


def read_status(port, diagnostic=False, timeout=12):
    import serial
    end = time.monotonic() + timeout
    marker = b'WL CHECK ' if diagnostic else b'WL WL-'
    while time.monotonic() < end:
        try:
            link = serial.Serial(None, 115200, timeout=.5, write_timeout=1)
            link.port, link.dtr, link.rts = port, True, False
            with link:
                link.reset_input_buffer()
                if not diagnostic:
                    try:
                        link.write(b'STATUS\n')
                    except serial.SerialTimeoutException:
                        # Continue reading the periodic report on this handle.
                        print('Waiting for the automatic USB status report.', flush=True)
                while time.monotonic() < end:
                    row = link.read_until(b'\n', 1024)
                    if row.startswith(marker):
                        if not diagnostic:
                            row += link.readline() + link.readline()
                        return row
        except serial.SerialException:
            time.sleep(.4)
    raise ValueError('No matching USB status. Check the port and the display before continuing.')


def ready(status):
    fields = status.split()
    require(len(fields) >= 2 and fields[0] == b'WL' and re.fullmatch(rb'WL-\d+\.\d+\.\d+-r\d+', fields[1])
            and all(x in fields for x in (b'tests=1111', b'busy=0', b'warm=0', b'queued=0',
                                          b'setup=0', b'demo=0', b'touch=1')),
            'Expected working Waterline firmware with setup, Demo and pending actions inactive.')


@contextlib.contextmanager
def loader(port, identity):
    import esptool
    identify(port, identity)
    dev = esptool.detect_chip(port)
    try:
        require(dev.CHIP_NAME == 'ESP32-S3' and not dev.secure_download_mode and
                bytes(dev.read_mac()).hex() == identity and dev.get_psram_cap() == 1,
                'Expected the same ESP32-S3 with 8 MiB of embedded PSRAM.')
        require(not dev.get_secure_boot_enabled() and not dev.get_flash_encryption_enabled(),
                'Protected chip. Do not flash.')
        dev = dev.run_stub()
        esptool.attach_flash(dev)
        require((dev.flash_id() >> 16) & 255 == 24, 'Expected 16 MiB flash.')
        yield dev
    finally:
        try:
            dev.hard_reset()
        finally:
            dev._port.close()


def backup(dev, directory, start, length):
    directory.mkdir(parents=True, exist_ok=False, mode=0o700)
    path = directory / ('app-slot.bin' if start else 'factory.bin')
    partial = path.with_suffix('.partial')
    md5, sha = hashlib.md5(), hashlib.sha256()
    with partial.open('xb') as dest:
        for pos in range(start, start + length, CHUNK):
            data = dev.read_flash(pos, CHUNK)
            require(len(data) == CHUNK and dev.flash_md5sum(pos, CHUNK) == hashlib.md5(data).hexdigest(),
                    'Incomplete backup. No write attempted.')
            dest.write(data)
            sha.update(data)
            md5.update(data)
            if (pos-start+CHUNK) % (1 << 20) == 0:
                print(f'Backed up {(pos-start+CHUNK) >> 20} of {length >> 20} MiB', flush=True)
        dest.flush()
        os.fsync(dest.fileno())
    require(dev.flash_md5sum(start, length) == md5.hexdigest() and
            hashlib.sha256(partial.read_bytes()).digest() == sha.digest(), 'Backup verification failed.')
    partial.rename(path)
    path.with_suffix('.sha256').write_text(sha.hexdigest() + '\n', encoding='ascii')
    print('Private backup verified.', flush=True)


def check_layout(dev, first):
    table = dev.read_flash(0x8000, 3072)
    known = table in (partition_table(), partition_table(True))
    require(len(table) == 3072 and known != first,
            'Unexpected layout. Check whether this is a first install or an update.')
    if first:
        require(b'waterlog' not in table and b'wlevents' not in table,
                'Existing Waterline data. Do not use first install.')
        require(dev.flash_md5sum(0xc00000, 0x300000) == hashlib.md5(b'\xff' * 0x300000).hexdigest(),
                'Journal area is in use. Leave this device unchanged.')


def program(dev, images, plan):
    import esptool
    chunks = [(offset, images[name]) for name, offset in plan.items()]
    esptool.write_flash(dev, chunks)
    esptool.verify_flash(dev, chunks)
    for offset, data in chunks:
        require(dev.flash_md5sum(offset, len(data)) == hashlib.md5(data).hexdigest(),
                'Flash verification failed. Keep the backup.')


def run(port, destination, release):
    kind, version, images = release
    first = kind == 'first-install'
    identity = identify(port)
    if not first:
        ready(read_status(port))
    with loader(port, identity) as dev:
        check_layout(dev, first)
        backup(dev, destination, 0 if first else APP, SIZE if first else SLOT)
        program(dev, images, FIRST if first else UPDATE)
    if first:
        print('Checking the offline display diagnostic.', flush=True)
        check = read_status(port, diagnostic=True, timeout=25)
        require(all(x in check.split() for x in (b'flash=16777216', b'ram=8388608', b'touch=1')),
                'Diagnostic failed. Keep the backup and inspect the board.')
        with loader(port, identity) as dev:
            check_layout(dev, False)
            require(dev.read_flash(0x8000, 3072) == partition_table() and
                    dev.flash_md5sum(APP, len(images['diagnostic.bin'])) ==
                    hashlib.md5(images['diagnostic.bin']).hexdigest(), 'Diagnostic image changed.')
            program(dev, images, UPDATE)
    status = read_status(port, timeout=35)
    identify(port, identity)
    require(status.startswith(b'WL ' + version.encode() + b' ') and
            all(x in status.split() for x in (b'tests=1111', b'touch=1', b'log=1', b'stored=1')),
            'Flash written. Boot or storage check failed. Do not repeat the first install.')
    print('Verified', version, 'on the same knob. No equipment commands sent by this installer.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port')
    parser.add_argument('--backup-dir', type=Path, help='New private folder outside the ZIP')
    parser.add_argument('--model', choices=(MODEL,), help='Confirm the exact physical model')
    parser.add_argument('--check', action='store_true', help='Verify package offline without USB')
    args = parser.parse_args()
    release = load()
    print(MODEL, release[0], release[1], 'package checks passed.', flush=True)
    if args.check:
        return
    if not (args.port and args.model and args.backup_dir):
        parser.error('Flashing requires --port, --model and --backup-dir.')
    require(not args.backup_dir.exists() and not args.backup_dir.resolve().is_relative_to(ROOT),
            'Choose a new private folder outside the extracted package.')
    from importlib.metadata import version
    require(version('esptool') == '5.6.0' and version('pyserial') == '3.5',
            'Install the versions in requirements.txt.')
    run(args.port, args.backup_dir, release)


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, KeyError, ImportError, IndexError) as exc:
        raise SystemExit(f'Installation stopped. {exc}') from None
