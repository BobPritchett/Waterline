"""Exercise PC enrollment against the firmware's exact synthetic layout."""
from pathlib import Path
import json
import re
import sys
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'tools'))
from commission import fixed_zone, identity, layout, observation


class Enrollment(unittest.TestCase):
    def setUp(self):
        fixture = (HERE / 'panel_fixture.h').read_text(encoding='utf-8')
        def rows(name):
            text = fixture.split('char ' + name + '[] = R"(', 1)[1].split(']})"', 1)[0]
            return json.loads(text + ']')
        types = {r['objnam']: r['params'] for r in rows('inventoryRows')}
        self.objects = []
        for row in rows('values'):
            kind = types[row['objnam']]
            self.objects.append(dict(id=row['objnam'], kind=kind['OBJTYP'],
                                     sub=kind.get('SUBTYP', ''), **row['params']))
        self.objects.append(dict(id='P0001', kind='PANEL', PANID='7', SNAME='Test'))
        self.expected = re.search('expected\\[\\] = "([a-f0-9]{64})"', fixture)[1]

    def test_fixed_zone(self):
        self.assertEqual(fixed_zone(-19800), 'LOC-5:30')
        self.assertEqual(fixed_zone(12600), 'LOC3:30')
        self.assertEqual(fixed_zone(-20700), 'LOC-5:45')
        self.assertEqual(fixed_zone(0), 'LOC0')
        self.assertEqual(fixed_zone(28800), 'LOC8')

    def test_unknown_heat_mode(self):
        pool = self.objects[1]
        pool.pop('HTMODE', None)
        expected = observation(self.objects)
        for invalid in ('HTMODE', '12', 'n/a', None, ''):
            pool['HTMODE'] = invalid
            self.assertEqual(observation(self.objects), expected)
        pool['HTMODE'] = '1'
        self.assertNotEqual(observation(self.objects), expected)

    def test_same_digest_as_device(self):
        self.assertTrue(layout(self.objects, 0))
        self.assertFalse(layout(self.objects, 1))
        self.assertEqual(identity(reversed(self.objects)), self.expected)
        self.objects[-1]['SNAME'] = 'Other'
        self.assertNotEqual(identity(self.objects), self.expected)

    def test_reused_ids_and_inactive_samples(self):
        original = observation(self.objects)
        spa, pool = self.objects[:2]
        spa['TEMP'] = '100'
        self.assertEqual(observation(self.objects), original)
        pool['TEMP'] = '87'
        self.assertNotEqual(observation(self.objects), original)
        self.assertEqual(identity(self.objects), self.expected)
        pool['SNAME'], spa['SNAME'] = 'Filtration', 'Therapy'
        self.assertTrue(layout(self.objects, 1))
        self.assertNotEqual(identity(self.objects), self.expected)


if __name__ == '__main__':
    unittest.main()
