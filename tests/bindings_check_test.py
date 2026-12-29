"""Tests that tools/bindings.py finds each kind of mistake in the bindings."""

import contextlib
import io
import pathlib
import sys
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools"))
import bindings


def binding(address, **values):
    row = dict.fromkeys(("provider", "answer", "source", "unlisted", "unbound", "owner"), "")
    return {"address": f"{address:08x}", "piece": "os", **row, **values}


class Check(unittest.TestCase):
    called = {a: {"name": "", "purpose": "", "reaches": ""} for a in (0x100, 0x200)}
    functions = [(0x100, 0x20), (0x1F0, 0x40), (0x300, 0x10)]

    def problems(self, *rows):
        return bindings.check(self.called, list(rows), self.functions)

    def test_complete(self):
        self.assertEqual(self.problems(binding(0x100), binding(0x200)), [])
        self.assertEqual(self.problems(binding(0x100), binding(0x200), binding(0x300, unlisted="does something")), [])
        self.assertEqual(self.problems(binding(0x100, provider="Sleep", source="3dbrew"), binding(0x200)), [])
        self.assertEqual(self.problems(binding(0x100, answer="0", source="3dbrew"), binding(0x200)), [])
        self.assertEqual(self.problems(binding(0x100), binding(0x200, owner="mm3d-decomp")), [])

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
            "answer and the source": [first, binding(0x200, answer="0")],
            "has both": [first, binding(0x200, provider="Sleep", answer="0", source="3dbrew")],
            "unknown owner": [first, binding(0x200, owner="somebody")],
            "cannot have a provider": [
                first, binding(0x200, provider="Sleep", source="3dbrew", owner="mm3d-decomp")],
            "or an answer": [first, binding(0x200, answer="0", source="3dbrew", owner="mm3d-decomp")],
            "not sorted": [second, first],
        }.items():
            with self.subTest(expected):
                problems = self.problems(*rows)
                self.assertEqual(len(problems), 1, problems)
                self.assertIn(expected, problems[0])

    def test_game_calls(self):
        provided = binding(0x100, provider="Sleep", source="3dbrew")
        unbound = {**provided, "unbound": "a reason"}
        source = "GAME_FUNCTION(0x00000100, void, ()) {\n}\n// GAME_FUNCTION(0x00000200, void, ())\n"
        self.assertEqual(bindings.find_game_calls(source), [0x100])
        self.assertEqual(bindings.find_game_code(source + "GAME_CODE(0x00000300, int, ());\n"), [0x300])
        for expected, arguments in {
            None: ([provided, binding(0x200)], [0x100], set()),
            "": ([provided], [], {0x100}),
            " ": ([unbound], [], set()),
            "defined twice": ([provided], [0x100, 0x100], set()),
            "has no provider": ([binding(0x100)], [0x100], set()),
            "not defined": ([binding(0x100, answer="0", source="3dbrew")], [], set()),
            "must be empty": ([unbound], [0x100], set()),
            "comes from mm3d-decomp": ([binding(0x100, owner="mm3d-decomp")], [0x100], set()),
            "say why not": ([provided], [], set()),
        }.items():
            with self.subTest(expected):
                problems = bindings.check_game_calls(*arguments)
                self.assertEqual(len(problems), 1 if expected and expected.strip() else 0, problems)
                self.assertIn(expected or "", "".join(problems) + " ")

    def test_names(self):
        symbols = {0x100: {"name": "Sleep", "mangled": ""}, 0x200: {"name": "Get", "mangled": "_ZN1A3GetEv"}}
        rows = [binding(a) for a in (0x100, 0x200, 0x300, 0x400)]
        self.assertIn("#define GAME_NAME_0x00000100 Sleep\n", bindings.generate_names([0x100], symbols))
        stand_ins = bindings.generate_stand_ins(rows, [0x100], {0x300}, symbols)
        self.assertEqual(stand_ins.splitlines()[1:], [
            "STAND_IN(0x00000200, _ZN1A3GetEv)", "STAND_IN(0x00000400, FUN_00000400)"])

    def test_summary(self):
        called = {a: {"calls_from_game": str(a >> 8)} for a in (0x100, 0x200, 0x300, 0x400)}
        rows = [
            binding(0x100, provider="Sleep"), binding(0x200, answer="0"), binding(0x300), binding(0x400, answer="0"),
            binding(0x500, provider="Sleep", unbound="a reason", unlisted="does something"),
            binding(0x600, owner="mm3d-decomp", unlisted="does something"),
        ]
        output = io.StringIO()
        with contextlib.redirect_stdout(output):
            bindings.summarise(called, rows, [0x100, 0x200])
        lines = output.getvalue().splitlines()
        self.assertEqual(lines[1].split(), ["os", "2", "2", "1", "1", "6"])
        self.assertIn("from 7 of 10 places", lines[-2])
        self.assertIn("can call 2 of them and has its own code for 1; 1 are not bound", lines[-1])


if __name__ == "__main__":
    unittest.main()
