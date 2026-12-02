"""Tests for tools/sync_rules.py. Run: python tools/tests/test_sync_rules.py"""
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "archlint"))
import sync_rules  # noqa: E402
import archlint  # noqa: E402


class SyncRulesTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.p = self.tmp.name
        self.copies = os.path.join(self.p, ".claude", "rules", "sandcastle")

    def tearDown(self):
        self.tmp.cleanup()

    def settings(self):
        with open(os.path.join(self.p, ".claude", "settings.json"), encoding="utf-8") as f:
            return json.load(f)

    def test_copies_match_masters_with_note_after_frontmatter(self):
        sync_rules.sync_rules(self.p)
        masters = sorted(n for n in os.listdir(sync_rules.MASTER_DIR) if n.endswith(".md"))
        self.assertEqual(masters, sorted(os.listdir(self.copies)))
        for n in masters:
            m = sync_rules.read(os.path.join(sync_rules.MASTER_DIR, n))
            c = sync_rules.read(os.path.join(self.copies, n))
            self.assertTrue(archlint.is_copy_of(c, m), n)
            lines = c.replace("\r\n", "\n").split("\n")
            if m.startswith("---"):
                self.assertEqual(lines[0], "---", n)  # frontmatter still on line 1
                end = lines.index("---", 1)
                self.assertIn("Copy of the master", lines[end + 1], n)
            else:
                self.assertIn("Copy of the master", lines[0], n)

    def test_removes_orphans_and_leaves_features(self):
        os.makedirs(self.copies)
        feat = os.path.join(self.p, ".claude", "rules", "features")
        os.makedirs(feat)
        for path in (os.path.join(self.copies, "gone.md"), os.path.join(feat, "f.md")):
            with open(path, "w") as f:
                f.write("x")
        done = sync_rules.sync_rules(self.p)
        self.assertFalse(os.path.exists(os.path.join(self.copies, "gone.md")))
        self.assertTrue(os.path.exists(os.path.join(feat, "f.md")))
        self.assertIn("removed gone.md (its master is gone)", done)
        self.assertEqual(sync_rules.sync_rules(self.p), [])  # second run: nothing to do

    def test_settings_merge_keeps_and_replaces(self):
        os.makedirs(os.path.join(self.p, ".claude"))
        old = {
            "model": "sonnet",
            "permissions": {"allow": ["Bash(git status)",
                                      "Bash(python C:/old/SandCastle/tools/compile_check.py:*)"]},
            "hooks": {"Stop": [{"hooks": [
                {"type": "command", "command": "python C:/old/SandCastle/tools/archlint/archlint.py --changed"},
                {"type": "command", "command": "echo mine"}]}]},
        }
        with open(os.path.join(self.p, ".claude", "settings.json"), "w") as f:
            json.dump(old, f)
        sync_rules.merge_settings(self.p)
        s = self.settings()
        self.assertEqual(s["model"], "sonnet")
        allow = s["permissions"]["allow"]
        self.assertIn("Bash(git status)", allow)
        self.assertNotIn("Bash(python C:/old/SandCastle/tools/compile_check.py:*)", allow)
        for r in sync_rules.allow_rules():
            self.assertIn(r, allow)
        stop = [h["command"] for e in s["hooks"]["Stop"] for h in e["hooks"]]
        self.assertEqual(stop, [sync_rules.STOP_CMD, "echo mine"])
        post = s["hooks"]["PostToolUse"]
        self.assertEqual(post, [{"matcher": "Edit|Write",
                                 "hooks": [{"type": "command", "command": sync_rules.HOOK_CMD}]}])
        self.assertEqual(sync_rules.merge_settings(self.p), [])  # second run: nothing to do

    def test_bad_json_is_refused(self):
        os.makedirs(os.path.join(self.p, ".claude"))
        with open(os.path.join(self.p, ".claude", "settings.json"), "w") as f:
            f.write("{ nope")
        with self.assertRaises(RuntimeError):
            sync_rules.merge_settings(self.p)


if __name__ == "__main__":
    unittest.main()
