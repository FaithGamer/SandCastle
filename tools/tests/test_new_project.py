"""Tests for tools/new_project.py. Run: python tools/tests/test_new_project.py"""
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
import new_project as np  # noqa: E402


class NameTest(unittest.TestCase):
    def test_good(self):
        for n in ("girlfriend", "Game_2", "_x"):
            self.assertIsNone(np.name_problem(n), n)

    def test_bad(self):
        for n in ("", "2game", "my game", "a-b", "con", "COM1", "class", "SandCastle", "x" * 65, "é"):
            self.assertIsNotNone(np.name_problem(n), n)


class TargetTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.d = self.tmp.name

    def tearDown(self):
        self.tmp.cleanup()

    def test_new_and_empty_are_fine(self):
        self.assertIsNone(np.target_problem(self.d, "fresh"))
        os.mkdir(os.path.join(self.d, "empty"))
        self.assertIsNone(np.target_problem(self.d, "empty"))

    def test_refuses(self):
        os.mkdir(os.path.join(self.d, "full"))
        open(os.path.join(self.d, "full", "x"), "w").close()
        open(os.path.join(self.d, "afile"), "w").close()
        self.assertIn("isn't empty", np.target_problem(self.d, "full"))
        self.assertIn("is a file", np.target_problem(self.d, "afile"))
        self.assertIn("doesn't exist", np.target_problem(os.path.join(self.d, "nope"), "g"))
        self.assertIn("SandCastle repo", np.target_problem(np.REPO, "g"))


class FillTest(unittest.TestCase):
    def test_triple_brace_and_binary(self):
        v = {"GUID": "ab-cd", "PROJECT": "g"}
        self.assertEqual(np.fill("{{{GUID}}} {{PROJECT}}", v), "{ab-cd} g")
        data = b"\0{{PROJECT}}"
        self.assertEqual(np.fill_bytes(data, v), data)


class MoveLinesTest(unittest.TestCase):
    def test_moves_bullets(self):
        to_fill = "- (To fill in: x.)"
        text = "\n".join(["## Worktrees and building", "", "- In a new worktree, run `a`: b",
                          "  c.", "- Before reporting, run `d`: e", "  f.", "- Never a full build.", "",
                          "**Worktrees:** w", to_fill, ""])
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "CLAUDE.md")
            with open(p, "w", encoding="utf-8", newline="") as f:
                f.write(text)
            self.assertIsNone(np.move_worktree_lines(p, to_fill))
            out = open(p, encoding="utf-8").read().split("\n")
        self.assertEqual(out[:4], ["## Worktrees and building", "", "- Never a full build.", ""])
        self.assertEqual(out[5][:15], "- Nothing to li")
        self.assertEqual(out[6:10], ["- In a new worktree, run `a`: b", "  c.", "- Before reporting, run `d`: e",
                                     "  f."])


class CreateTest(unittest.TestCase):
    def test_create_without_codespeak(self):
        with tempfile.TemporaryDirectory() as d:
            target = np.create("tgame", d, codespeak=False, say=lambda _l: None)
            names = set(os.listdir(target))
            self.assertTrue({"tgame.slnx", "tgame.vcxproj", "CLAUDE.md", ".claude", "archlint.json"} <= names)
            self.assertNotIn("todo.md", names)
            for here, dirs, files in os.walk(target):
                dirs[:] = [x for x in dirs if x != ".git"]
                for f in files:
                    self.assertNotIn("{{", f)
                    with open(os.path.join(here, f), "rb") as fh:
                        data = fh.read()
                    if b"\0" not in data:
                        self.assertNotIn(b"{{PROJECT}}", data, f)
                        self.assertNotIn(b"{{SANDCASTLE}}", data, f)
                        self.assertNotIn(b"{{GUID}}", data, f)
            tracked = subprocess.run(["git", "ls-files"], cwd=target, capture_output=True, text=True).stdout
            self.assertIn("art/icon.ico", tracked)
            self.assertIn(".claude/settings.json", tracked)
            with self.assertRaises(np.StepError):  # not empty any more
                np.create("tgame", d, codespeak=False, say=lambda _l: None)


if __name__ == "__main__":
    unittest.main()
