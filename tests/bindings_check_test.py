"""Tests that tools/bindings.py finds each kind of mistake in the bindings."""

import pathlib
import sys
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import bindings


def binding(address, **values):
    row = {"address": f"{address:08x}", "piece": "os", "provider": "", "source": "", "unlisted": ""}
    return {**row, **values}


class Check(unittest.TestCase):
    called = {a: {"name": "", "purpose": "", "reaches": ""} for a in (0x100, 0x200)}
    functions = [(0x100, 0x20), (0x1F0, 0x40), (0x300, 0x10)]

    def problems(self, *rows):
        return bindings.check(self.called, list(rows), self.functions)

    def test_complete(self):
        self.assertEqual(self.problems(binding(0x100), binding(0x200)), [])
        self.assertEqual(self.problems(binding(0x100), binding(0x200), binding(0x300, unlisted="does something")), [])
        self.assertEqual(self.problems(binding(0x100, provider="Sleep", source="3dbrew"), binding(0x200)), [])

    def test_mistakes(self):
        first, second = binding(0x100), binding(0x200)
        for expected, rows in {
            "0x000200 (not identified) has no binding": [first],
            "0x000100 has 2 bindings": [first, first, second],
            "is not in 3ds_functions.csv": [first, second, binding(0x300)],
            "must be empty": [first, binding(0x200, unlisted="does something")],
            "is not in any function": [first, second, binding(0x310, unlisted="does something")],
            "unknown piece": [first, binding(0x200, piece="sound")],
            "malformed provider": [first, binding(0x200, provider="a b", source="3dbrew")],
            "needs both": [first, binding(0x200, provider="Sleep")],
            "not sorted": [second, first],
        }.items():
            with self.subTest(expected):
                problems = self.problems(*rows)
                self.assertEqual(len(problems), 1, problems)
                self.assertIn(expected, problems[0])


if __name__ == "__main__":
    unittest.main()
