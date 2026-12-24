#!/usr/bin/env python3
"""Checks that no file of the game is in the repository, in any commit that leads to the current one.

A file is refused when its extension or its first bytes are those of a format the game or a dump of it uses, and when it
is not text: nothing in this repository needs a binary file. A file that a later commit removes still counts, because it
stays in the history.

Usage: python3 tools/check_game_files.py
"""

import subprocess
import sys

# Dumps and executables, then the formats of the game's files. .gitignore has the same ones.
EXTENSIONS = """
    3ds 3dsx app bin cci cia code cxi ncch sav
    bcfnt bclim bcsar bcstm bcwav ccb cmab cmb colb csab ctxb gar gfb gmsg gzf jhm jslide linkb lzs mfl mfpj mfpk
    moflex ptxb raw scd shbin tbd vwx zar zsi
""".split()

# Where a format's magic is, and the magic.
MAGICS = [(0x100, b"NCSD"), (0x100, b"NCCH")] + [(0, magic) for magic in (
    b"IVFC", b".code\0", b"GAR\2", b"GAR\5", b"ZAR\1", b"LzS\1", b"ZSI\1", b"ZSI\t", b"cmb ", b"csab", b"cmab", b"ctxb",
    b"lkb\1", b"colb", b"ccb\0", b"tbd\0", b"gfb\5", b"gfb\6", b"VX\1\3", b"GMSG", b"GZFX", b"MFPJ", b"MFPK", b"MFL ",
    b"scd\1", b"JHNT", b"JSLD", b"\0BDJ", b"DVLB", b"CSAR", b"CSTM", b"CWAV", b"CSEQ", b"CBNK", b"CWSD", b"CWAR",
    b"CGRP", b"\x4c\x32\xaa\xab")]


def find_problem(path, data):
    """Why the file may not be in the repository, or None."""
    name = path.rsplit("/", 1)[-1].lower()
    for extension in name.split(".")[1:]:
        if extension in EXTENSIONS:
            return f"has the extension .{extension}"
    for offset, magic in MAGICS:
        if data[offset:offset + len(magic)] == magic:
            return f"starts like a file of the game ({magic.decode('latin-1').strip()!r})"
    if b"\0" in data:
        return "is not text"
    try:
        data.decode("utf-8")
    except UnicodeDecodeError:
        return "is not text"
    return None


def git(*arguments, **options):
    return subprocess.run(["git", *arguments], check=True, stdout=subprocess.PIPE, **options).stdout


def list_files(directory):
    """The id and path of every file in every commit; a file that several commits share is listed once."""
    if git("rev-parse", "--is-shallow-repository", cwd=directory).strip() == b"true":
        raise SystemExit("the history is not complete here; fetch all of it first")
    files = set()
    for commit in git("rev-list", "HEAD", cwd=directory).decode().split():
        for entry in git("ls-tree", "-r", "-z", commit, cwd=directory).split(b"\0"):
            if entry:
                details, path = entry.split(b"\t", 1)
                kind, identity = details.split()[1:]
                if kind == b"blob":  # not the submodule
                    files.add((identity.decode(), path.decode("utf-8", "replace")))
    return sorted(files, key=lambda file: (file[1], file[0]))


def read_files(identities, directory):
    """The contents of files, by id."""
    output = git("cat-file", "--batch", cwd=directory, input="".join(i + "\n" for i in identities).encode())
    contents, position = {}, 0
    for identity in identities:
        end = output.index(b"\n", position)
        size = int(output[position:end].split()[2])
        contents[identity] = output[end + 1:end + 1 + size]
        position = end + size + 2
    return contents


def check(directory="."):
    files = list_files(directory)
    contents = read_files(sorted({identity for identity, _ in files}), directory)
    problems = []
    for identity, path in files:
        problem = find_problem(path, contents[identity])
        if problem:
            problems.append(f"{path} ({identity[:10]}) {problem}")
    return len(files), problems


def main():
    count, problems = check()
    for problem in problems:
        print(problem, file=sys.stderr)
    print(f"{count} files in the history, {len(problems)} that may not be there")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
