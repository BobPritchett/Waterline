"""Exercise the read-only USB protocol with synthetic frames only."""
from io import StringIO
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from export_logs import download, HEADERS


class Link:
    def __init__(self, lines):
        self.data = b'\r\n'.join(lines) + b'\r\n'
        self.sent = []

    def reset_input_buffer(self):
        pass

    def write(self, command):
        self.sent.append(command)

    @property
    def in_waiting(self):
        return min(len(self.data),19)

    def read(self, length):
        part,self.data=self.data[:length],self.data[length:]
        return part


class Exports(unittest.TestCase):
    def test_events(self):
        out = StringIO()
        link = Link([b'WL ctrl=00', b'WL EXPORT EVENTS', b'WL ROW 1,0,5,boot,-1,1,0,0',
                     b'WL ROW 2,1790000000,7,poll,1,0,1200,-57', b'WL END 2'])
        self.assertEqual(download(link, 'events', out), 2)
        self.assertEqual(link.sent, [b'EXPORT EVENTS\n'])
        self.assertTrue(out.getvalue().startswith(HEADERS['events'] + '\n1,'))

    def test_history(self):
        out = StringIO()
        link = Link([b'WL EXPORT HISTORY', b'WL ROW 123,pool,,55.0,,',
                     b'WL ROW 123,filtration,88.0,55.0,104.0,1', b'WL END 2'])
        self.assertEqual(download(link, 'history', out), 2)
        self.assertEqual(link.sent, [b'EXPORT HISTORY\n'])
        self.assertTrue(out.getvalue().startswith(HEADERS['history']))

    def test_invalid_incomplete_and_private(self):
        row = b'WL ROW 2,0,5,boot,-1,1,0,0'
        for part in ([b'WL EXPORT ABORT'], [b'WL END 1'], [row, row],
                     [b'WL ROW 1,0,4,=invalid,-1,0,0,0']):
            with self.assertRaises(ValueError):
                download(Link([b'WL EXPORT EVENTS'] + part), 'events', StringIO())


if __name__ == '__main__':
    unittest.main()
