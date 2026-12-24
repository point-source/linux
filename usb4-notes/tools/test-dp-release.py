# SPDX-License-Identifier: GPL-2.0-only
"""For Humans. Exercise direct DP removal ordering with synthetic journal data."""

from itertools import permutations
import json
from pathlib import Path
import runpy
import unittest

measure = runpy.run_path(str(Path(__file__).with_name("dp-release.py")))["measure"]
NHI = "thunderbolt-apple-nhi host: "
DCP = "apple-dcp display: "
ROUTE = "0:5 <-> 1:13 (DP): "
MESSAGES = {
    "activate": NHI + ROUTE + "activating",
    "unplug": NHI + "0:1: switch unplugged",
    "deactivate": NHI + ROUTE + "deactivating",
    "stop": NHI + "control channel stopped",
    "hotplug": DCP + "dcp_hotplug() connected:0",
    "withdraw": DCP + "DP source loss: withdrawal returned 0",
    "disable": DCP + "keeping IOMFB alive across external connector disconnect",
    "idle": "apple-display-crossbar mux: Switched dpin0 to disconnected state",
}


def trace(order, **overrides):
    for i, event in enumerate(order):
        yield json.dumps({
            "_TRANSPORT": "kernel",
            "_BOOT_ID": "sample",
            "_SOURCE_MONOTONIC_TIMESTAMP": str(i * 17),
            "__MONOTONIC_TIMESTAMP": str(4000 + i * 100),
            "MESSAGE": overrides.get(event, MESSAGES[event]),
        })


class ReleaseTest(unittest.TestCase):
    def test_watched(self):
        for middle in permutations(("deactivate", "hotplug", "stop", "withdraw", "disable")):
            order = ("activate", "unplug", *middle, "idle")
            valid = (middle.index("deactivate") < middle.index("stop") and
                     middle.index("hotplug") < middle.index("disable"))
            with self.subTest(order=order):
                if valid:
                    times = measure(trace(order))
                    self.assertEqual(list(times), list(order[2:]))
                    self.assertEqual(set(times.values()), {17})
                else:
                    with self.assertRaises(ValueError):
                        measure(trace(order))

    def test_regular_and_missing_worker(self):
        normal = ("activate", "unplug", "deactivate", "stop", "hotplug", "disable", "idle")
        self.assertEqual(sum(measure(trace(normal)).values()), 85)
        swapped = (*normal[:3], "hotplug", "stop", *normal[-2:])
        with self.assertRaises(ValueError):
            measure(trace(swapped))

    def test_wrong_reply(self):
        for result in ("-5", "1", "", "0 trailing"):
            reply = DCP + "DP source loss: withdrawal returned " + result
            with self.assertRaises(ValueError):
                measure(trace(MESSAGES, withdraw=reply))

    def test_ambiguous_data(self):
        with self.assertRaises(ValueError):
            measure(trace([*MESSAGES, "withdraw"]))
        with self.assertRaises(ValueError):
            measure(trace(MESSAGES, deactivate=NHI + "0:4 <-> 1:13 (DP): deactivating"))
        with self.assertRaises(ValueError):
            measure(trace(MESSAGES, withdraw=MESSAGES["withdraw"].replace("display", "other")))


if __name__ == "__main__":
    unittest.main()
