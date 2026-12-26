"""Exercise real release archives against a simulated 16 MiB flash and USB transport."""
from contextlib import nullcontext, redirect_stdout
from pathlib import Path
import hashlib
import importlib.util
import io
import sys
import tempfile
import types
import unittest
from unittest.mock import patch
import zipfile

release = factory = None


class Flash:
    def __init__(self, data):
        self.bytes = bytearray(data)
        self.calls = []

    def read_flash(self, start, count):
        return self.bytes[start:start+count]

    def flash_md5sum(self, start, count):
        return hashlib.md5(self.read_flash(start, count)).hexdigest()

    def write(self, chunks):
        self.calls.append([start for start, data in chunks])
        for start, data in chunks:
            assert start % 4096 == 0
            end = (start + len(data) + 4095) // 4096 * 4096
            self.bytes[start:end] = data.ljust(end-start, b'\xff')

    def verify(self, chunks):
        for start, data in chunks:
            if self.read_flash(start, len(data)) != data:
                raise ValueError('mismatch')


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        if release is None:
            self.skipTest('Run test_install.py with the directory containing the packaged ZIPs.')
        td = tempfile.TemporaryDirectory()
        self.addCleanup(td.cleanup)
        self.work = Path(td.name)
        self.first = self.unpack('first-install')
        self.update = self.unpack('update')
        spec = importlib.util.spec_from_file_location('installer', self.first/'install.py')
        self.tool = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.tool)
        self.stock = (factory.read_bytes() if factory else
                      b'\x55'*0xc00000 + b'\xff'*0x300000 + b'\x88'*0x100000)
        self.assertEqual(len(self.stock), self.tool.SIZE)
        self.dev = Flash(self.stock)

    def unpack(self, kind):
        archive, = release.glob(f'*-{kind}.zip')
        with zipfile.ZipFile(archive) as z:
            self.assertIsNone(z.testzip())
            z.extractall(self.work/kind)
        return self.work/kind

    def simulate(self, root, folder, status=None, diagnostic=None):
        t = self.tool
        info = t.load(root)
        normal = f'WL {info[1]} tests=1111 busy=0 warm=0 queued=0 setup=0 demo=0 touch=1 log=1 stored=1'.encode()
        check = b'WL CHECK flash=16777216 ram=8388608 touch=1'
        fake = types.SimpleNamespace(write_flash=Flash.write, verify_flash=Flash.verify)
        with (patch.dict(sys.modules, esptool=fake),
              patch.object(t, 'identify', return_value='fixture'),
              patch.object(t, 'loader', return_value=nullcontext(self.dev)),
              patch.object(t, 'read_status', side_effect=[diagnostic or check if root==self.first else status or normal, normal]),
              redirect_stdout(io.StringIO())):
            t.run('fixture', self.work/folder, info)

    def test_install_then_update(self):
        self.assertEqual((self.first/'install.py').read_bytes(), (self.update/'install.py').read_bytes())
        self.simulate(self.first, 'backup')
        self.assertEqual((self.work/'backup/factory.bin').read_bytes(), self.stock)
        self.assertEqual(self.dev.calls, [[0, 0x8000, 0xe000, 0x10000], [0x10000]])
        self.assertEqual(self.dev.bytes[0x9000:0xe000], self.stock[0x9000:0xe000])
        self.assertEqual(self.dev.bytes[0x610000:], self.stock[0x610000:])
        self.assertEqual((self.first/'waterline.bin').read_bytes(), (self.update/'waterline.bin').read_bytes())
        self.dev.bytes[0xc00000:] = b'\x7e'*0x400000
        before = self.dev.bytes[:]
        self.simulate(self.update, 'second')
        self.assertEqual(self.dev.calls[-1], [0x10000])
        self.assertEqual((self.work/'second/app-slot.bin').read_bytes(), before[0x10000:0x610000])
        self.assertEqual(self.dev.bytes, before)

    def test_legacy_table_and_mismatch(self):
        self.dev.bytes[0x8000:0x8c00] = self.tool.partition_table(True)
        self.tool.check_layout(self.dev, False)
        with self.assertRaises(ValueError):
            self.simulate(self.first, 'wrong')
        self.dev.bytes[0x8091] ^= 1
        with self.assertRaises(ValueError):
            self.simulate(self.update, 'wrong')
        self.assertFalse(self.dev.calls)

    def test_refusal(self):
        self.dev.bytes[0xefffff] = 0
        with self.assertRaises(ValueError):
            self.simulate(self.first, 'busy')
        self.dev.bytes[0x8000:0x8c00] = self.tool.partition_table()
        for field in ('warm', 'busy', 'queued', 'setup', 'demo'):
            status = b'WL WL-1.3.1-r3 tests=1111 busy=0 warm=0 queued=0 setup=0 demo=0 touch=1'
            with self.assertRaises(ValueError):
                self.simulate(self.update, 'bad', status=status.replace(field.encode()+b'=0', field.encode()+b'=1'))
        with self.assertRaises(FileExistsError):
            self.simulate(self.update, 'update')
        (self.update/'waterline.bin').write_bytes(b'corrupt')
        with self.assertRaises(ValueError):
            self.simulate(self.update, 'tampered')
        self.assertFalse(self.dev.calls)

    def test_failed_backup(self):
        with patch.object(self.dev, 'flash_md5sum', return_value='bad'), self.assertRaises(ValueError):
            self.simulate(self.update, 'unrecognized')
        self.dev.bytes[0x8000:0x8c00] = self.tool.partition_table()
        with patch.object(self.dev, 'flash_md5sum', return_value='bad'), self.assertRaises(ValueError):
            self.simulate(self.update, 'bad')
        self.assertFalse(self.dev.calls)

    def test_failed_diagnostic(self):
        with self.assertRaises(ValueError):
            self.simulate(self.first, 'backup', diagnostic=b'WL CHECK flash=16777216 ram=8388608 touch=0')
        self.assertEqual(self.dev.calls, [[0, 0x8000, 0xe000, 0x10000]])

    def test_periodic_status_after_write_timeout(self):
        from unittest.mock import MagicMock
        link = MagicMock()
        link.__enter__.return_value = link
        link.write.side_effect = TimeoutError
        link.read_until.return_value = b'WL WL-1.3.2-r1 tests=1111 touch=1\n'
        link.readline.side_effect = [b'WL ctrl=11 busy=0 warm=0 queued=0 setup=0 demo=0\n', b'WL screen=2\n']
        serial = types.SimpleNamespace(Serial=lambda *args, **kwargs: link, SerialTimeoutException=TimeoutError)
        with patch.dict(sys.modules, serial=serial), redirect_stdout(io.StringIO()):
            self.tool.ready(self.tool.read_status('fixture'))


if __name__ == '__main__':
    release = Path(sys.argv.pop(1))
    factory = Path(sys.argv.pop(1)) if len(sys.argv)>1 else None
    unittest.main()
