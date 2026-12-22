# SPDX-License-Identifier: GPL-2.0
"""For Humans — synthetic cases for the offline DisplayPort log reader."""

from pathlib import Path
import runpy
import unittest

api = runpy.run_path(str(Path(__file__).with_name("dp-startup.py")))
summarize = api["summarize"]
mode_ready = api["mode_ready"]
rate = "AFK-COMPACT call ep=2c intf=1 group=0 command=9 in=" + "00" * 16 + "1e000000"
drive = "AFK-COMPACT reply ep=2c intf=1 group=1 command=4 out=" + "00" * 20


def startup(*, repeat=False, early=False, query=True):
    rows = [(1, rate), (1.1, "display HPD asserted"), (1.2, "select_mode(color:3)")]
    if query:
        rows.append((1.39, drive))
    if repeat:
        rows.append((1.4, rate))
    rows += [(1.49, "mode_set_gated() link: 1"), (1.52, "hdcp-auth-sess on interface 1"),
             (1.53, "hdcp-auth-sess on interface 2")]
    if early:
        rows.append((2.53, "IOAVVideoInterface terminated"))
    return [f"[ {t}] {line}" for t, line in rows] + ["[ 8.2] end of trace"]


class StartupTest(unittest.TestCase):
    def test_repeat_can_survive(self):
        self.assertEqual(next(summarize(startup(repeat=True)))[:2], ("repeat", "survived"))

    def test_early_without_repeat(self):
        self.assertEqual(next(summarize(startup(early=True)))[:2], ("no-repeat-seen", "early"))

    def test_missing_reply(self):
        self.assertEqual(next(summarize(startup(query=False)))[0], "partial")

    def test_short_log(self):
        self.assertEqual(next(summarize(startup()[:-1]))[1], "unknown")

    def test_clock_reset(self):
        with self.assertRaises(ValueError):
            list(summarize(startup() * 2))

    def test_no_mode_after_reconnect(self):
        self.assertFalse(mode_ready(startup(early=True) + ["[9] display HPD asserted"]))

    def test_late_failure(self):
        self.assertFalse(mode_ready(startup() + ["[9] prepareLink() failed"]))

    def test_fresh_mode(self):
        self.assertTrue(mode_ready(startup()))
        self.assertFalse(mode_ready(["[1] mode_set_gated() link: 1"]))
        self.assertFalse(mode_ready(startup() + ["[9] select_mode(color:4)"]))

    def test_inactive_link(self):
        lines = [line.replace("link: 1", "link: 0") for line in startup()]
        self.assertFalse(mode_ready(lines))
        self.assertEqual(list(summarize(lines)), [])

    def test_suspend_or_lost_tunnel(self):
        for boundary in ["PM: suspend entry", "display HPD removed", "setHPD(0)",
                         "flip_done timed out", "(DP): deactivating"]:
            self.assertFalse(mode_ready(startup() + ["[9] " + boundary]))


if __name__ == "__main__":
    unittest.main()
