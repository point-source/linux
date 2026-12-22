# SPDX-License-Identifier: GPL-2.0
"""For Humans — synthetic examples for the saved TMU counter reader."""
from pathlib import Path
import runpy
import unittest

api = runpy.run_path(str(Path(__file__).with_name("usb4-tmu.py")))
decode = api["decode"]
read_windows = api["read_windows"]
summarize = api["summarize"]


class TestCounters(unittest.TestCase):
    def setUp(self):
        self.rows = ["dfp 1 2 0xffffffff 0 1023", "ufp 2 4 0 0 0",
                     "dfp 8 9 7 0 0", "ufp 9 10 0x70000 0 7"]

    def test_fields(self):
        self.assertEqual(decode(0x20001, 0x40003, 0xc0000000 | 7 << 20 | 6 << 10 | 5),
                         (1, 2, 3, 4, 5, 6, 7))

    def test_clear_on_read(self):
        groups = read_windows(self.rows + ["dfp 14 17 3 0 0"])
        short, long, totals = summarize(groups["dfp"])
        self.assertEqual((short, long), (12, 16))
        self.assertEqual(totals, [(10, False)] + [(0, False)] * 6)
        self.assertEqual(summarize(groups["ufp"])[2][4], (7, False))

    def test_saturation(self):
        rows = read_windows(self.rows + ["ufp 12 13 0xffff 0 1023"])["ufp"]
        totals = summarize(rows)[2]
        self.assertEqual(totals[0], (65535, True))
        self.assertEqual(totals[1], (7, False))
        self.assertEqual(totals[4], (1030, True))

    def test_positive_control(self):
        rows = read_windows(self.rows[:2] + ["dfp 8 9 0x70007 0x70000 0",
                                           "ufp 9 10 0x70007 7 0"])
        self.assertEqual(summarize(rows["dfp"])[2][3], (7, False))
        self.assertEqual(summarize(rows["ufp"])[2][2], (7, False))

    def test_bad_reads(self):
        for line in ("dfp 12 13 0 0 0", "ufp 10 9 0 0 0", "ufp 4 8 0 0 0",
                     "ufp 9 10 -1 0 0", "ufp 9 10 0 0 4294967296", "bad"):
            with self.subTest(line=line), self.assertRaises(ValueError):
                read_windows(self.rows[:3] + [line])
        with self.assertRaises(ValueError):
            read_windows(["dfp 0 1 0 0 0", "dfp 2 3 0 0 0",
                          "ufp 10 11 0 0 0", "ufp 12 13 0 0 0"])


if __name__ == "__main__":
    unittest.main()
