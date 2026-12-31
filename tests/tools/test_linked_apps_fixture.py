#!/usr/bin/env python3
"""Tests of the linked apps tools/linked_apps_fixture.py puts on a simulated card."""
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import linked_apps_fixture as fixture  # noqa: E402


class Fixture(unittest.TestCase):
    def test_one_waiting_one_allowed(self):
        with tempfile.TemporaryDirectory() as card:
            boreale = os.path.join(card, "config", "boreale")
            fixture.write(boreale)
            self.assertFalse(fixture.allowed(boreale, fixture.WAITING[0]))
            self.assertTrue(fixture.allowed(boreale, fixture.ALLOWED[0]))
            with open(os.path.join(boreale, "relay-requests.json"), encoding="utf-8") as f:
                requests = json.load(f)["requests"]
            self.assertEqual([(r["module"], r["name"]) for r in requests], [fixture.WAITING])
            with open(os.path.join(boreale, "agent.log"), encoding="utf-8") as f:
                self.assertTrue(all(f" app={fixture.ALLOWED[0]} " in line for line in f))

    def test_a_second_run_starts_again(self):
        with tempfile.TemporaryDirectory() as card:
            fixture.write(card)
            with open(os.path.join(card, "relay-grants.json"), "w", encoding="utf-8") as f:
                f.write('{"schema":1,"apps":{}}')
            fixture.write(card)
            self.assertTrue(fixture.allowed(card, fixture.ALLOWED[0]))


if __name__ == "__main__":
    unittest.main()
