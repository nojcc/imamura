"""Tests that tools/check_game_files.py finds files of the game, in any commit, and lets the rest pass."""

import pathlib
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
import check_game_files as checker


class FindProblem(unittest.TestCase):
    def test_allowed(self):
        for path, data in {
            "src/main.cpp": b"int main() {}\n",
            "docs/formats.md": b"`GAR\\2` and CSAR are magics\n",
            "notes.txt": "a table — with a dash\n".encode(),
            "empty": b"",
            ".gitignore": b"*.zsi\n",
        }.items():
            with self.subTest(path):
                self.assertIsNone(checker.find_problem(path, data))

    def test_refused(self):
        for path, data in {
            "scene.zsi": b"",
            "a/zelda.GAR.lzs": b"text\n",
            "model.cmb.txt": b"text\n",
            "renamed.txt": b"CSAR and more\n",
            "archive": b"GAR\2",
            "image.dat": bytes(0x100) + b"NCSD",
            "code.dat": b"\x01\x00\xa0\xe3",
            "picture.png": b"\x89PNG\r\n",
        }.items():
            with self.subTest(path):
                self.assertIsNotNone(checker.find_problem(path, data))

    def test_same_extensions_as_gitignore(self):
        ignored = (ROOT / ".gitignore").read_text(encoding="utf-8").split()
        self.assertEqual([e for e in checker.EXTENSIONS if f"*.{e}" not in ignored], [])


class History(unittest.TestCase):
    def test_every_commit(self):
        with tempfile.TemporaryDirectory() as directory:
            def git(*arguments):
                subprocess.run(["git", "-c", "user.name=test", "-c", "user.email=test@example.com",
                                "-c", "commit.gpgsign=false", *arguments], cwd=directory, check=True,
                               stdout=subprocess.DEVNULL)

            def commit(name, data):
                path = pathlib.Path(directory, name)
                if data is None:
                    path.unlink()
                else:
                    path.write_bytes(data)
                git("add", "--all")
                git("commit", "--quiet", "--message", name)

            git("init", "--quiet")
            commit("readme.md", b"hello\n")
            commit("other.md", b"hello\n")
            self.assertEqual(checker.check(directory), (2, []))
            commit("music.dat", b"CSTM")
            commit("music.dat", None)
            count, problems = checker.check(directory)
            self.assertEqual((count, len(problems)), (3, 1))
            self.assertIn("music.dat", problems[0])


if __name__ == "__main__":
    unittest.main()
