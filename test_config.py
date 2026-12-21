"""Configuration tests use synthetic inputs and never contact equipment."""
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from dashboard import Monitor
from intellicenter import load_panels


class ConfigTests(unittest.TestCase):
    def setUp(self):
        temp = self.enterContext(tempfile.TemporaryDirectory(dir=Path(__file__).parent))
        self.path = Path(temp) / 'panels.json'
        self.config = {
            'therapy': {'name': 'B', 'host': '10.42.0.2', 'aliases': {'One': 'Two'}},
            'shared': {'name': 'A', 'host': '10.42.0.1'},
        }

    def load(self):
        self.path.write_text(json.dumps(self.config), encoding='utf-8-sig')
        return load_panels(self.path)

    def test_roles_and_display_aliases(self):
        a, b = self.load()
        self.assertEqual((a.name, a.therapy, b.name, b.therapy), ('A', False, 'B', True))
        monitor = Monitor(b)
        fixture = [{'kind': 'PUMP', 'SNAME': 'One'}]
        with patch.object(monitor.reader, 'snapshot', return_value=fixture):
            device = monitor.get()['devices'][0]
        self.assertEqual(device['displayName'], 'Two')
        self.assertEqual(device['SNAME'], 'One')

    def test_missing_and_example(self):
        with self.assertRaisesRegex(ValueError, 'panels.example'):
            load_panels(self.path)
        with self.assertRaisesRegex(ValueError, 'IPv4'):
            load_panels(Path(__file__).with_name('panels.example.json'))
        self.path.write_text('{', encoding='utf-8')
        with self.assertRaisesRegex(ValueError, 'JSON'):
            load_panels(self.path)

    def test_bad_targets(self):
        for host in ('10.42.0.2', 'example.org', '127.0.0.1', '203.0.113.1', None, 7):
            with self.subTest(host=host), self.assertRaises(ValueError):
                self.config['shared']['host'] = host
                self.load()

    def test_incomplete_or_invalid_config(self):
        self.config['shared']['aliases'] = ['invalid']
        with self.assertRaises(ValueError):
            self.load()
        del self.config['shared']
        with self.assertRaises(ValueError):
            self.load()
