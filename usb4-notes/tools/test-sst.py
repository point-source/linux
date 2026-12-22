# SPDX-License-Identifier: GPL-2.0
"""For Humans — deterministic tests for the offline SST packet calculations."""

from pathlib import Path
import runpy
import unittest

api = runpy.run_path(str(Path(__file__).with_name("dp-sst.py")))
read_counts = api["read_counts"]
idle_rates = api["idle_rates"]
active_floor = api["active_floor"]
compare = api["compare"]


class TestSST(unittest.TestCase):
    def test_hbr3(self):
        blank, clock = idle_rates(8100)
        self.assertEqual(blank, 98876.953125)
        self.assertAlmostEqual(clock, 476.837158203125)

    def test_other_rates(self):
        for mbps in (1620, 2700, 5400):
            self.assertEqual(idle_rates(mbps)[0] * 8192, mbps * 100000)
            self.assertEqual(idle_rates(mbps)[1], idle_rates(8100)[1])
        with self.assertRaises(ValueError):
            idle_rates(10000)

    def test_uncompressed(self):
        self.assertEqual(active_floor(5120, 2160, 30, 30), 4860000)
        self.assertEqual(active_floor(1920, 1080, 60, 24), 1458000)
        for rate in (0, -1, float('nan'), float('inf')):
            with self.assertRaises(ValueError):
                active_floor(1920, 1080, rate, 24)

    def test_intervals(self):
        rows = read_counts(["# start", "0 1 0", "", "4 5 400"])
        self.assertEqual(compare(rows, 100), (4, 80, 100, 400 / 3, -100, 100))

    def test_frozen_counter(self):
        rows = read_counts(["1 1 456", "2 2 456"])
        self.assertEqual(compare(rows, 50), (1, 0, 0, 0, 50, 50))

    def test_high_word(self):
        rows = read_counts(["1 1 4294967295", "2 2 4294967297"])
        self.assertEqual(compare(rows, 2)[2], 2)

    def test_invalid(self):
        for line in ("1 2 2", "5 4 3", "3 3 0", "nan 4 3", "3 inf 3",
                     "3 4 -1", f"3 4 {2**64 - 1}", "3 4", ""):
            with self.subTest(line=line), self.assertRaises(ValueError):
                read_counts(["0 1 1", line])


if __name__ == "__main__":
    unittest.main()
