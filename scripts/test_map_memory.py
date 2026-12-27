"""Regression tests for complete, ordered eight-map memory traces."""
from pathlib import Path
import unittest
from unittest.mock import patch

from verify_map_memory import PHASES, ROUTE, summarize


def trace(rounds=10):
    stops = ROUTE * rounds
    lines = []
    for i, name in enumerate(stops, 1):
        if i > 1:
            for k, phase in enumerate(PHASES):
                lines.append(f'[MAP-MEM] {i} {name} {phase} ws={100+k} private=50 peak=200 '
                             f'commitPeak=210 local={60+k*2} shared=0')
        lines.append(f'[P6-MAP] hop={i}/{len(stops)} {name} valid=90 bike=1m | ws={100+i} private=50 peak=200 gpu=10MiB')
    lines.append(f'[VERIFY-EIGHT-MAPS] PASS | hops={len(stops)} peakWS=200MiB')
    return '\n'.join(lines)


def check(text, **kwargs):
    with patch.object(Path, 'read_text', return_value=text):
        return summarize('ride.log', **kwargs)


class TourTest(unittest.TestCase):
    def test_full_tour(self):
        result = check(trace())
        self.assertEqual(result['ws']['first'], 102)
        self.assertEqual(result['ws']['rounds_8_10'], 181)
        self.assertEqual(result['phases']['overlap']['local']['maximum'], 2)
        self.assertEqual(result['phases']['installed']['shared']['maximum'], 0)

    def test_long_tour(self):
        result = check(trace(20), rounds=20)
        self.assertEqual(result['ws']['rounds_8_10'], 181)
        self.assertEqual(result['ws']['last_three'], 271)
        self.assertEqual(len(result['ws']['visits']), 20)
        with self.assertRaises(ValueError):
            check(trace(), rounds=20)
        with self.assertRaises(ValueError):
            check(trace(9), rounds=9)
        with self.assertRaises(ValueError):
            check(trace(20).replace('[MAP-MEM] 179', 'missing'), rounds=20)

    def test_unavailable_budget(self):
        result = check(trace().replace('local=62', 'local=-1.0', 1))
        self.assertIsNone(result['phases']['decoded']['local'])
        self.assertEqual(result['phases']['decoded']['ws']['maximum'], 1)

    def test_missing_or_mixed_samples(self):
        text = trace()
        for a, b in [('valid=90', 'valid=89'), ('gpu=10', 'gpu=12'),
                     ('overlap', 'before'), ('hop=4/', 'hop=5/'),
                     ('[MAP-MEM]', ''), ('PASS', 'FAIL')]:
            with self.subTest(a=a), self.assertRaises(ValueError):
                check(text.replace(a, b, 1), baseline=True)
        old = '\n'.join(s for s in text.splitlines() if not s.startswith('[MAP-MEM]'))
        self.assertNotIn('phases', check(old, baseline=True))
        with self.assertRaises(ValueError):
            check(old)
