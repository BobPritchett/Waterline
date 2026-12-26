"""Check the standalone artifact that GitHub Pages publishes."""
from html import unescape
import unittest

from build_demo import build, read


class DemoTests(unittest.TestCase):
    def test_public_demo(self):
        html = build()
        self.assertIn('Knob simulator', html)
        self.assertIn('dial.sync([]);', html)
        notice = html.split('<pre>', 1)[1].split('</pre>', 1)[0]
        self.assertEqual(read('LICENSE').split(), unescape(notice).split())
        self.assertIn("connect-src 'none'", html)
        self.assertNotIn('<button>Live</button>', html)
        self.assertNotRegex(html, r'DialSession\.heatingSeed\s*=')
        self.assertNotRegex(html, r'fetch\s*\(|/api/|<script[^>]*\bsrc=')
