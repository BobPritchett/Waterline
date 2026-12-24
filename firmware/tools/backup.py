"""Read only. Verify a fresh 16 MiB image on a positively identified ESP32-S3."""
from pathlib import Path
import hashlib
import sys

import esptool
from serial.tools import list_ports

BASE = Path(__file__).resolve().parents[2] / 'local'
BLOCK = 65536
SIZE = 16 * 1024**2


def main():
    if len(sys.argv) != 2:
        sys.exit('Supply the identified ELECROW COM port.')
    port, = [p for p in list_ports.comports() if p.device == sys.argv[1]]
    if (port.vid, port.pid) != (0x303A, 0x1001) or not port.serial_number:
        sys.exit('Unexpected device')
    BASE.mkdir(exist_ok=True)
    final = BASE / 'factory.bin'
    partial = BASE / 'factory.partial'
    checksum = BASE / 'factory.sha256'
    if final.exists() or checksum.exists():
        sys.exit('An existing backup must be preserved.')
    rom = esptool.detect_chip(port.device)
    if rom.CHIP_NAME != 'ESP32-S3' or bytes(rom.read_mac()).hex() != port.serial_number.replace(':', '').lower():
        sys.exit('Chip mismatch')
    dev = rom.run_stub()
    esptool.attach_flash(dev)
    if (dev.flash_id() >> 16) & 255 != 24:
        sys.exit('Expected 16 MiB flash')
    try:
        with partial.open('ab') as stream:
            if stream.tell() % BLOCK or stream.tell() > SIZE:
                sys.exit('Invalid partial backup length.')
            for offset in range(stream.tell(), SIZE, BLOCK):
                data = dev.read_flash(offset, BLOCK)
                if len(data) != BLOCK or dev.flash_md5sum(offset, BLOCK) != hashlib.md5(data).hexdigest():
                    sys.exit('Block verification failed.')
                stream.write(data)
        image = partial.read_bytes()
        if len(image) != SIZE or dev.flash_md5sum(0, SIZE) != hashlib.md5(image).hexdigest():
            sys.exit('Full readback mismatch. Keep the original device untouched.')
        partial.rename(final)
        checksum.write_text(hashlib.sha256(image).hexdigest())
        print('Full device image verified.')
    finally:
        dev.hard_reset()


if __name__ == '__main__':
    main()
