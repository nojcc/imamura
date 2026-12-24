#!/usr/bin/env python3
"""Checks that every 3DS function the game calls has a binding, and writes the table the program is built with.

docs/3ds_functions.csv lists the functions. src/bindings/functions.csv says which piece of libimamura each belongs to and
which library function provides it; one without a provider gets a stand-in that records the call.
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
DECOMP = ROOT / "mm3d-decomp/config/us/functions.csv"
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
        if bool(binding["provider"]) != bool(binding["source"]):
            problems.append(f"{name} needs both a provider and the source of its behaviour, or neither")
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


def summarise(called, bindings):
    total = collections.Counter()
    provided = collections.Counter()
    calls = collections.Counter()
    for binding in bindings:
        function = called.get(int(binding["address"], 16))
        places = int(function["calls_from_game"]) if function else 0
        total[binding["piece"]] += 1
        calls["all"] += places
        if binding["provider"]:
            provided[binding["piece"]] += 1
            calls["provided"] += places
    print(f"{'Piece':<12}{'Provided':>9}{'Stand-in':>9}{'Total':>7}")
    for piece in sorted(total):
        print(f"{piece:<12}{provided[piece]:>9}{total[piece] - provided[piece]:>9}{total[piece]:>7}")
    print(f"{'All':<12}{provided.total():>9}{total.total() - provided.total():>9}{total.total():>7}")
    print(f"The functions provided are called from {calls['provided']} of {calls['all']} places in the game.")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output", type=pathlib.Path, help="write the C++ table here")
    arguments = parser.parse_args()

    called = {int(f["address"], 16): f for f in read(FUNCTIONS) if int(f["calls_from_game"])}
    bindings = read(BINDINGS)
    functions = sorted((int(f["address"], 16), int(f["size"])) for f in read(DECOMP) if f["kind"] == "func")
    problems = check(called, bindings, functions)
    if problems:
        print("\n".join(problems), file=sys.stderr)
        return 1
    if arguments.output:
        arguments.output.parent.mkdir(parents=True, exist_ok=True)
        arguments.output.write_text(generate(called, bindings), encoding="utf-8")
    else:
        summarise(called, bindings)
    return 0


if __name__ == "__main__":
    sys.exit(main())
