#!/usr/bin/env python3
"""Checks that every 3DS function the game calls has a binding, and writes the table the program is built with.

docs/3ds_functions.csv lists the functions. src/bindings/functions.csv says which piece of libimamura each belongs to
and which library function provides it. One that has nothing to do on this system has an answer there instead, which it
always gives. Any other gets a stand-in that records the call, unless mm3d-decomp has code for it.

One whose owner is mm3d-decomp is part of Nintendo's code above the functions libimamura replaces, so its code is to
come from there. It cannot have a provider, an answer or a function in one of the two files below.

src/bindings/game_calls.cpp and graphics_calls.cpp have the functions the game's code is linked with, each under its
address. The names come from mm3d-decomp when the program is built, so they follow it when it renames a function. The
same goes for the game's own functions that these files call, which they declare with GAME_CODE.
"""

import argparse
import bisect
import collections
import csv
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
FUNCTIONS = ROOT / "docs/3ds_functions.csv"
BINDINGS = ROOT / "src/bindings/functions.csv"
GAME_CALLS = [ROOT / "src/bindings/game_calls.cpp", ROOT / "src/bindings/graphics_calls.cpp"]
DECOMP = ROOT / "mm3d-decomp/config/us/functions.csv"
MATCHED = ROOT / "mm3d-decomp/config/us/matched.csv"
SYMBOLS = ROOT / "mm3d-decomp/symbols/functions.csv"
DECOMP_NAME = "mm3d-decomp"
PIECES = {"os", "time", "video", "input", "audio", "system", "file", "graphics", "movie", "unassigned"}


def read(path):
    with open(path, newline="", encoding="utf-8") as file:
        return list(csv.DictReader(file))


def describe(function):
    """The function's name, or else what is known about it."""
    if function["name"]:
        return function["name"]
    if function["purpose"]:
        return function["purpose"]
    return "reaches " + function["reaches"] if function["reaches"] else "not identified"


def is_inside(address, functions):
    """Whether one of the decompilation's functions covers the address. A few SDK functions start inside one."""
    index = bisect.bisect_right(functions, (address, float("inf"))) - 1
    return index >= 0 and address < functions[index][0] + functions[index][1]


def find_game_calls(source):
    """The addresses a source file defines a function for."""
    return [int(a, 16) for a in re.findall(r"^GAME_FUNCTION\((0x[0-9A-F]{8}),", source, re.MULTILINE)]


def find_game_code(source):
    """The addresses of the game's own functions that a source file calls."""
    return [int(a, 16) for a in re.findall(r"^GAME_CODE\((0x[0-9A-F]{8}),", source, re.MULTILINE)]


def link_name(address, symbols):
    """The name mm3d-decomp's code is linked with."""
    symbol = symbols.get(address, {"name": "", "mangled": ""})
    return symbol["mangled"] or symbol["name"] or f"FUN_{address:08x}"


def check_game_calls(bindings, game_calls, matched):
    """Returns the functions with a provider or an answer that should be defined and are not, and the other way
    round."""
    problems = [f"0x{a:06X} is defined twice" for a, n in collections.Counter(game_calls).items() if n > 1]
    owned = {int(b["address"], 16) for b in bindings if b["owner"]}
    problems += [f"0x{a:06X} is defined but comes from mm3d-decomp" for a in game_calls if a in owned]
    game_calls = [a for a in game_calls if a not in owned]
    provided = {int(b["address"], 16): b for b in bindings if b["provider"] or b["answer"]}
    problems += [f"0x{a:06X} is defined but has no provider or answer" for a in game_calls if a not in provided]
    for address, binding in provided.items():
        if address in game_calls:
            if binding["unbound"]:
                problems.append(f"0x{address:06X} is defined, so its unbound column must be empty")
        elif address not in matched and not binding["unbound"]:
            problems.append(f"0x{address:06X} is not defined; define it or say why not in the unbound column")
    files = " or ".join(path.name for path in GAME_CALLS)
    return [f"{p} ({files})" for p in problems]


def check(called, bindings, functions):
    """Returns the problems found, as text. functions is a sorted list of addresses and sizes."""
    problems = []
    count = collections.Counter(int(b["address"], 16) for b in bindings)
    problems += [f"0x{a:06X} has {n} bindings" for a, n in count.items() if n > 1]
    problems += [f"0x{a:06X} ({describe(f)}) has no binding" for a, f in called.items() if a not in count]
    for binding in bindings:
        address = int(binding["address"], 16)
        name = f"0x{address:06X}"
        if address not in called and not binding["unlisted"]:
            problems.append(f"{name} is not in {FUNCTIONS.name}; if it is needed, describe it in the unlisted column")
        if address in called and binding["unlisted"]:
            problems.append(f"{name} is in {FUNCTIONS.name}, so its unlisted column must be empty")
        if not is_inside(address, functions):
            problems.append(f"{name} is not in any function of mm3d-decomp")
        if binding["piece"] not in PIECES:
            problems.append(f"{name} has an unknown piece: {binding['piece']}")
        if binding["provider"] and not re.fullmatch(r"\w+", binding["provider"]):
            problems.append(f"{name} has a malformed provider: {binding['provider']}")
        if binding["provider"] and binding["answer"]:
            problems.append(f"{name} has both a provider and an answer")
        if binding["owner"] not in ("", DECOMP_NAME):
            problems.append(f"{name} has an unknown owner: {binding['owner']}")
        if binding["owner"] and (binding["provider"] or binding["answer"]):
            problems.append(f"{name} comes from {binding['owner']}, so it cannot have a provider or an answer")
        if bool(binding["provider"] or binding["answer"]) != bool(binding["source"]):
            problems.append(f"{name} needs both a provider or answer and the source of its behaviour, or neither")
    if [int(b["address"], 16) for b in bindings] != sorted(int(b["address"], 16) for b in bindings):
        problems.append(f"{BINDINGS.name} is not sorted by address")
    return problems


def generate(called, bindings):
    """The table as C++. Naming each provider makes the build fail when the library does not have it."""
    lines = ["// Written by tools/bindings.py.", "static const Imamura::Function kFunctions[] = {"]
    for binding in bindings:
        address = int(binding["address"], 16)
        name = binding["unlisted"] or describe(called[address])
        name = name.replace("\\", "\\\\").replace('"', '\\"').replace("?", "\\?")
        provider = f'"{binding["provider"]}"' if binding["provider"] else "nullptr"
        lines.append(f'    {{0x{address:08X}, "{name}", "{binding["piece"]}", {provider}}},')
    lines.append("};")
    for provider in sorted({b["provider"] for b in bindings if b["provider"]}):
        lines.append(f"static_assert(&Imamura::{provider} != nullptr);")
    return "\n".join(lines) + "\n"


def generate_names(game_calls, symbols):
    """The names of the functions at these addresses, as macros that are looked up by address."""
    lines = ["// Written by tools/bindings.py."]
    lines += [f"#define GAME_NAME_0x{a:08X} {link_name(a, symbols)}" for a in sorted(set(game_calls))]
    return "\n".join(lines) + "\n"


def generate_stand_ins(bindings, game_calls, matched, symbols):
    """The functions that only have a stand-in. One mm3d-decomp has matched code for is left to that code."""
    lines = ["// Written by tools/bindings.py."]
    for address in (int(b["address"], 16) for b in bindings):
        if address not in game_calls and address not in matched:
            lines.append(f"STAND_IN(0x{address:08X}, {link_name(address, symbols)})")
    return "\n".join(lines) + "\n"


def summarise(called, bindings, game_calls):
    kinds = ("Provided", "Answered", "Stand-in", "Decomp", "Total")
    counts = collections.defaultdict(collections.Counter)
    calls = collections.Counter()
    for binding in bindings:
        function = called.get(int(binding["address"], 16))
        kind = ("Provided" if binding["provider"] else "Answered" if binding["answer"] else
                "Decomp" if binding["owner"] else "Stand-in")
        calls[kind] += int(function["calls_from_game"]) if function else 0
        for piece in (binding["piece"], "All"):
            counts[piece].update((kind, "Total"))
    print(f"{'Piece':<12}" + "".join(f"{k:>9}" for k in kinds))
    for piece in sorted(counts, key=lambda p: (p == "All", p)):
        print(f"{piece:<12}" + "".join(f"{counts[piece][k]:>9}" for k in kinds))
    known = calls["Provided"] + calls["Answered"]
    print(f"Those provided or answered are called from {known} of {calls.total()} places in the game.")
    others = [b for b in bindings if (b["provider"] or b["answer"]) and int(b["address"], 16) not in game_calls]
    unbound = sum(bool(b["unbound"]) for b in others)
    print(f"Game code can call {len(game_calls)} of them and has its own code for {len(others) - unbound}; "
          f"{unbound} are not bound yet.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=pathlib.Path, help="write the C++ files to this directory")
    arguments = parser.parse_args()

    called = {int(f["address"], 16): f for f in read(FUNCTIONS) if int(f["calls_from_game"])}
    bindings = read(BINDINGS)
    functions = sorted((int(f["address"], 16), int(f["size"])) for f in read(DECOMP) if f["kind"] == "func")
    matched = {int(f["address"], 16) for f in read(MATCHED)}
    symbols = {int(s["vaddr"], 16): s for s in read(SYMBOLS)}
    sources = [path.read_text(encoding="utf-8") for path in GAME_CALLS]
    game_calls = [a for source in sources for a in find_game_calls(source)]
    game_code = [a for source in sources for a in find_game_code(source)]
    problems = check(called, bindings, functions) + check_game_calls(bindings, game_calls, matched)
    problems += [f"0x{a:06X} is called but mm3d-decomp has no matched code for it" for a in game_code
                 if a not in matched]
    if problems:
        print("\n".join(problems), file=sys.stderr)
        return 1
    if arguments.output:
        arguments.output.mkdir(parents=True, exist_ok=True)
        for name, text in {
            "function_table.inc": generate(called, bindings),
            "game_names.inc": generate_names(game_calls + game_code, symbols),
            "stand_ins.inc": generate_stand_ins(bindings, game_calls, matched, symbols),
        }.items():
            (arguments.output / name).write_text(text, encoding="utf-8")
    else:
        summarise(called, bindings, game_calls)
    return 0


if __name__ == "__main__":
    sys.exit(main())
