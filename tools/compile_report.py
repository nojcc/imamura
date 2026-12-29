#!/usr/bin/env python3
"""Measures how much of the decompilation's matched code compiles with a 64-bit host compiler.

    python3 tools/compile_report.py                   # print the totals
    python3 tools/compile_report.py --markdown FILE   # also append them to FILE as Markdown
    python3 tools/compile_report.py --json FILE       # also write every function's result to FILE
    python3 tools/compile_report.py --errors          # also print the errors, grouped by cause

The matched functions are the rows of config/us/matched.csv in the decompilation, and a function's size is its code
size in config/us/functions.csv, so the totals agree with the decompilation's own progress report.

Each file is compiled unchanged, with src/compat/decomp.h included ahead of it for the armcc intrinsics clang lacks and
for the types that have another size here.

A function compiles when its source file compiles to an object that defines it. Errors belong to the file: one error
keeps every function of the file out of the count.

A function that compiles can still read its structures at the wrong offsets, because pointers grow from 4 to 8 bytes.
Each file that compiles is therefore also compiled to LLVM IR for the 3DS's 32-bit ARM, and a function has moved
fields when the structure offsets or array strides it uses differ between the two. Sizes passed as plain numbers and
the contents of data tables are not compared.

Needs Python 3.9 and clang. Exits with 0 whatever the totals are, and with 1 when nothing could be measured.
"""

import argparse
import collections
import concurrent.futures
import csv
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COMPAT = ROOT / "src" / "compat" / "decomp.h"
DEFAULT_TARGET = "arm64-apple-macos11"
ORIGINAL_TARGET = "armv6k-none-eabi"
# The original flags that change what the source means, in clang's spelling.
FLAGS = "-x c++ -std=gnu++98 -fsigned-char -fno-rtti -fno-exceptions -ferror-limit=0 -fno-caret-diagnostics".split()

# (cause, group, pattern), first match wins.
CAUSES = (
    ("armcc intrinsic", "armcc-only code", r"undeclared identifier '__"),
    ("armcc `__svc` declaration", "armcc-only code", r"type specifier is required|after top level declarator"),
    ("armcc inline assembly", "armcc-only code", r"expected 'volatile', 'inline', 'goto'|unknown register name"),
    ("pointer cast to a 32-bit integer", "32-bit assumptions", r"cast from pointer to smaller type"),
    (
        "`size_t` and `uintptr_t` declared as 32-bit",
        "32-bit assumptions",
        r"typedef redefinition|takes type size_t|include <new>",
    ),
    ("array sized from a 32-bit layout", "32-bit assumptions", r"array is too large|negative size"),
)


def cause_of(message):
    for cause, group, pattern in CAUSES:
        if re.search(pattern, message):
            return cause, group
    return "other", "anything else"


# ---- LLVM IR: the structure offsets each function uses


def split_types(text):
    """Splits a comma-separated list of types, leaving nested ones whole."""
    out, depth, start = [], 0, 0
    for i, c in enumerate(text):
        if c in "[{<(":
            depth += 1
        elif c in "]}>)":
            depth -= 1
        elif c == "," and not depth:
            out.append(text[start:i].strip())
            start = i + 1
    last = text[start:].strip()
    return out + [last] if last else out


class Layout:
    """Sizes and field offsets of a module's types."""

    def __init__(self, types, pointer):
        self.types = types
        self.pointer = pointer
        self.cache = {}

    def fields(self, t):
        body = self.types.get(t, t)
        packed = body.startswith("<{")
        inner = body[2:-2] if packed else body[1:-1]
        offsets, at, align = [], 0, 1
        for f in split_types(inner):
            size, a = self.measure(f)
            a = 1 if packed else a
            at = (at + a - 1) // a * a
            offsets.append(at)
            at += size
            align = max(align, a)
        return offsets, (at + align - 1) // align * align, align

    def measure(self, t):
        if t not in self.cache:
            self.cache[t] = self._measure(t)
        return self.cache[t]

    def _measure(self, t):
        if t == "ptr":
            return self.pointer, self.pointer
        if t in ("float", "double"):
            n = 4 if t == "float" else 8
            return n, n
        m = re.fullmatch(r"i(\d+)", t)
        if m:
            n = max(1, int(m.group(1)) // 8)
            return n, min(n, 16)
        m = re.fullmatch(r"\[(\d+) x (.*)\]", t)
        if m:
            size, align = self.measure(m.group(2))
            return int(m.group(1)) * size, align
        if self.types.get(t) == "opaque":
            return 0, 1
        if t[0] in "%{" or t.startswith("<{"):
            _, size, align = self.fields(t)
            return size, align
        m = re.fullmatch(r"<(\d+) x (.*)>", t)
        if m:
            n = int(m.group(1)) * self.measure(m.group(2))[0]
            return n, n
        raise ValueError("unknown type " + t)


TYPE_DEF = re.compile(r'^(%(?:"[^"]*"|[\w.$-]+)) = type (.*)$')
DEFINE = re.compile(r'^define .*?@("[^"]*"|[\w.$-]+)\(')
ALIAS = re.compile(r'^@("[^"]*"|[\w.$-]+) = .*\balias .*, ptr @("[^"]*"|[\w.$-]+)$')
# A complete constructor or destructor (C1, D1) only calls the base one (C2, D2), or is an alias of it.
COMPLETE = re.compile(r"(?<=[A-Za-z0-9_])([CD])1(?=E)")
GEP = re.compile(r"getelementptr (?:inbounds |nuw |nusw )*\(?(.*)$")


def field_uses(path, pointer):
    """function -> set of (structure, "offset" or "stride", bytes) for one IR file."""
    types, functions, aliases, current = {}, {}, {}, None
    with open(path, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    for line in lines:
        m = TYPE_DEF.match(line)
        if m:
            types[m.group(1)] = m.group(2)
        m = ALIAS.match(line)
        if m:
            aliases[m.group(1).strip('"')] = m.group(2).strip('"')
    layout = Layout(types, pointer)
    for line in lines:
        m = DEFINE.match(line)
        if m:
            current = functions.setdefault(m.group(1).strip('"').lstrip("\1"), set())
        elif line == "}":
            current = None
        if current is None or "getelementptr" not in line:
            continue
        for part in line.split("getelementptr")[1:]:
            args = split_types(GEP.match("getelementptr" + part).group(1).split(")")[0])
            source, indices = args[0], [a.split()[-1] for a in args[2:] if not a.startswith("!")]
            if not indices:
                continue
            if indices[0] != "0" and source.startswith("%"):
                current.add((source, "stride", layout.measure(source)[0]))
            t = source
            for i in indices[1:]:
                if t.startswith("["):
                    t = re.fullmatch(r"\[\d+ x (.*)\]", t).group(1)
                    if i != "0" and t.startswith("%"):
                        current.add((t, "stride", layout.measure(t)[0]))
                    continue
                body = types.get(t, t)
                inner = body[2:-2] if body.startswith("<{") else body[1:-1]
                current.add((t, "offset", layout.fields(t)[0][int(i)]))
                t = split_types(inner)[int(i)]
    for name in list(functions):
        functions[name] = functions[name] | functions.get(COMPLETE.sub(r"\g<1>2", name), set())
    for name, target in aliases.items():
        functions[name] = functions.get(target, set())
    return functions


# ---- compiling


def compile_unit(job):
    """Compiles one source file; returns (unit, errors, {function: whether it uses moved fields}).

    The value is None for a function the 32-bit build does not define."""
    cxx, target, decomp, unit, out = job
    source = next(p for p in (unit + ".cpp", unit + ".c") if (decomp / p).is_file())
    base = Path(out) / unit.replace("/", "__")
    includes = ["-Iinclude", "-Isrc", "-include", str(COMPAT)]

    def clang(target_, *args):
        cmd = [cxx, "-target", target_, *FLAGS, "-w", *includes, *args]
        return subprocess.run(cmd, cwd=decomp, capture_output=True, text=True, errors="replace")

    ir = str(base) + ".ll"
    r = clang(target, "-S", "-emit-llvm", source, "-o", ir)
    if r.returncode == 0:
        # From the IR to an object, so that a failure in code generation counts too.
        obj = [cxx, "-target", target, "-w", "-c", ir, "-o", str(base) + ".o"]
        r = subprocess.run(obj, capture_output=True, text=True, errors="replace")
    if r.returncode != 0:
        errors = [line for line in r.stderr.splitlines() if "error: " in line]
        return unit, errors or [r.stderr.strip() or "exit status %d" % r.returncode], {}

    original = str(base) + ".32.ll"
    r = clang(ORIGINAL_TARGET, "-ffreestanding", "-S", "-emit-llvm", source, "-o", original)
    here = field_uses(ir, 8)
    there = field_uses(original, 4) if r.returncode == 0 else {}
    moved = {f: uses != there[f] if f in there else None for f, uses in here.items()}
    for suffix in (".ll", ".o", ".32.ll"):
        Path(str(base) + suffix).unlink(missing_ok=True)
    return unit, [], moved


def read_csv(path):
    with open(path, newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def measure(cxx, target, decomp, jobs):
    sizes = {r["address"]: int(r["code"]) for r in read_csv(decomp / "config/us/functions.csv")}
    mangled = {r["vaddr"]: r["mangled"] for r in read_csv(decomp / "symbols/functions.csv")}
    matched = read_csv(decomp / "config/us/matched.csv")
    units = sorted({r["unit"] for r in matched})
    with tempfile.TemporaryDirectory() as out:
        work = [(cxx, target, decomp, u, out) for u in units]
        with concurrent.futures.ProcessPoolExecutor(jobs) as pool:
            results = {r[0]: r[1:] for r in pool.map(compile_unit, work, chunksize=8)}
    functions = []
    for r in matched:
        errors, moved = results[r["unit"]]
        found = [n for n in (mangled.get(r["address"]), r["name"]) if n in moved]
        status = "error" if errors else "compiles" if found else "undefined"
        functions.append(
            {
                "address": r["address"],
                "name": r["name"],
                "unit": r["unit"],
                "size": sizes[r["address"]],
                "status": status,
                "moved_fields": moved[found[0]] if found else None,
                "causes": sorted({cause_of(e)[0] for e in errors}),
            }
        )
    return functions, {u: r[0] for u, r in results.items() if r[0]}


# ---- output


def tally(functions, test=lambda f: True):
    chosen = [f for f in functions if test(f)]
    return sum(f["size"] for f in chosen), len(chosen)


def summary(functions):
    total = tally(functions)
    rows = [
        ("Matched code", total),
        ("Compiles", tally(functions, lambda f: f["status"] == "compiles")),
        ("Compiles, but uses moved fields", tally(functions, lambda f: f["status"] == "compiles" and f["moved_fields"])),
        ("Does not compile", tally(functions, lambda f: f["status"] != "compiles")),
    ]
    return [(n, b, 100 * b / total[0], c, 100 * c / total[1]) for n, (b, c) in rows]


def markdown(rows, version, target):
    lines = [
        "### Matched code that compiles for `%s`" % target,
        "",
        "| | Bytes | % | Functions | % |",
        "|---|---:|---:|---:|---:|",
    ]
    lines += ["| %s | %s | %.2f | %s | %.2f |" % (n, f"{b:,}", bp, f"{c:,}", cp) for n, b, bp, c, cp in rows]
    return "\n".join(lines + ["", version, ""])


def print_errors(functions, errors):
    units = collections.defaultdict(set)
    messages = collections.defaultdict(collections.Counter)
    for unit, lines in errors.items():
        for line in lines:
            key = cause_of(line)
            units[key].add(unit)
            messages[key][line.split("error: ", 1)[-1]] += 1
    for key in sorted(units, key=lambda k: (k[1], -len(units[k]))):
        size, count = tally(functions, lambda f: f["unit"] in units[key])
        alone = tally(functions, lambda f: f["unit"] in units[key] and f["causes"] == [key[0]])
        print("\n%s: %s" % (key[1], key[0]))
        print("  %d files, %d bytes, %d functions" % (len(units[key]), size, count))
        print("  the only cause for %d bytes, %d functions" % alone)
        for message, n in messages[key].most_common(6):
            print("  %4d  %s" % (n, message))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--cxx", default=os.environ.get("CXX", "clang++"), help="clang to use (default: $CXX or clang++)")
    ap.add_argument("--target", default=DEFAULT_TARGET, help="target triple (default: %(default)s)")
    ap.add_argument("--decomp", type=Path, default=ROOT / "mm3d-decomp", help="path of the decompilation")
    ap.add_argument("--jobs", type=int, default=os.cpu_count(), help="files compiled at once (default: every core)")
    ap.add_argument("--markdown", metavar="FILE", help="append the totals to FILE as Markdown")
    ap.add_argument("--json", metavar="FILE", help="write every function's result to FILE")
    ap.add_argument("--errors", action="store_true", help="print the errors, grouped by cause")
    args = ap.parse_args()

    decomp = args.decomp.resolve()
    if not (decomp / "config/us/matched.csv").is_file():
        sys.exit("compile_report: no decompilation in %s; run git submodule update --init" % args.decomp)
    if not shutil.which(args.cxx):
        sys.exit("compile_report: %s not found" % args.cxx)
    version = subprocess.run([args.cxx, "--version"], capture_output=True, text=True).stdout.split("\n")[0]
    if "clang" not in version:
        sys.exit("compile_report: %s is not clang" % args.cxx)

    functions, errors = measure(args.cxx, args.target, decomp, args.jobs)
    if not any(f["status"] == "compiles" for f in functions):
        sys.exit("compile_report: nothing compiled; the first error was:\n%s" % next(iter(errors.values()))[0])
    rows = summary(functions)
    print("%s, %s" % (version, args.target))
    for name, size, size_pct, count, count_pct in rows:
        print("%-32s %9s bytes %6.2f%% %7s functions %6.2f%%" % (name, f"{size:,}", size_pct, f"{count:,}", count_pct))
    undefined = [f for f in functions if f["status"] == "undefined"]
    if undefined:
        print("In a file that compiles, but not defined by it: %s" % ", ".join(f["name"] for f in undefined))
    unknown = [f for f in functions if f["status"] == "compiles" and f["moved_fields"] is None]
    if unknown:
        print("Fields not compared, not in the 32-bit build: %d functions" % len(unknown))
    if args.errors:
        print_errors(functions, errors)
    if args.markdown:
        with open(args.markdown, "a", encoding="utf-8") as f:
            f.write(markdown(rows, version, args.target))
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(functions, f, indent=1)
            f.write("\n")


if __name__ == "__main__":
    main()
