"""archlint tests. Run: python tools/archlint/tests/test_archlint.py"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.normpath(os.path.join(HERE, ".."))
SCRIPT = os.path.join(TOOL, "archlint.py")
SAMPLES = os.path.join(HERE, "samples")
sys.path.insert(0, TOOL)

import archlint  # noqa: E402


def problems(relpath, root=SAMPLES, baseline=None):
    cfg = archlint.load_config(root)
    return archlint.file_problems(root, relpath, cfg, baseline if baseline is not None else {})


def found(relpath, **kw):
    return sorted((p.check, p.line) for p in problems(relpath, **kw))


def run(args, stdin=None, cwd=None):
    return subprocess.run([sys.executable, SCRIPT] + args, input=json.dumps(stdin) if stdin is not None else "",
                          capture_output=True, text=True, cwd=cwd)


def git(root, *args):
    subprocess.run(["git", "-C", root] + list(args), check=True, capture_output=True)


class TempProject(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="archlint_")
        os.makedirs(os.path.join(self.root, "src", "system"))
        self.write("archlint.json", "{}")

    def tearDown(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def write(self, relpath, text):
        path = os.path.join(self.root, relpath)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        return path

    def git_init(self):
        git(self.root, "init", "-q")
        git(self.root, "config", "user.email", "archlint@test")
        git(self.root, "config", "user.name", "archlint test")
        git(self.root, "add", "-A")
        git(self.root, "commit", "-q", "-m", "start")


class Samples(unittest.TestCase):
    """Each check: a passing and a failing sample."""

    def test_gamesys_member(self):
        self.assertEqual(found("src/system/GoodSys.h"), [])
        got = problems("src/system/BadMemberSys.h")
        self.assertEqual([p.check for p in got], ["gamesys-member"] * 4)
        self.assertEqual([p.line for p in got], [13, 14, 15, 16])
        self.assertIn("`counter`", got[0].msg)
        self.assertIn("(systems.md)", got[0].text())

    def test_assets_get(self):
        self.assertEqual(found("src/system/GoodSys.cpp"), [])
        self.assertEqual(found("src/system/BadAssetSys.cpp"), [("assets-get", 11), ("assets-get", 15)])

    def test_ui_call(self):
        self.assertEqual(found("src/system/GoodSysUi.cpp"), [])
        self.assertEqual(found("src/system/BadUiSys.cpp"), [("ui-call", 6), ("ui-call", 7), ("ui-call", 8)])

    def test_update_name(self):
        self.assertEqual(found("src/system/BadUpdateSys.cpp"),
                         [("update-name", 6), ("update-name", 7), ("update-name", 9)])

    def test_data_scope(self):
        self.assertEqual(found("src/system/GoodSys.cpp"), [])
        self.assertEqual(found("src/system/AppDataSys.cpp"), [])   # app-wide CreateData in OnStart is fine
        self.assertEqual(found("src/system/SessionSys.cpp"), [])   # session data, created/deleted on events
        got = problems("src/system/BadScopeSys.cpp")
        self.assertEqual([(p.check, p.line) for p in got], [("data-scope", 13), ("data-scope", 19)])
        self.assertIn("CreateData() in OnEnterRun(), a PushEnter state callback", got[0].msg)
        self.assertIn("DeleteData() in OnExitRun(), a PushExit", got[1].msg)
        self.assertIn("(systems.md)", got[0].text())
        got = problems("src/system/ScopedSys.cpp")
        self.assertEqual([(p.check, p.line) for p in got], [("data-scope", 17)])
        self.assertIn("calls SetScope", got[0].msg)

    def test_data_scope_off_by_default(self):
        root = tempfile.mkdtemp(prefix="archlint_")
        try:
            shutil.copytree(os.path.join(SAMPLES, "src"), os.path.join(root, "src"))
            with open(os.path.join(root, "archlint.json"), "w") as f:
                f.write("{}")
            self.assertEqual(found("src/system/BadScopeSys.cpp", root=root), [])
            self.assertEqual(found("src/system/ScopedSys.cpp", root=root), [])
        finally:
            shutil.rmtree(root, ignore_errors=True)

    def test_glsl_reserved(self):
        self.assertEqual(found("assets/shaders/good.frag"), [])
        got = problems("assets/shaders/bad.frag")
        self.assertEqual(sorted({p.msg.split("`")[1] for p in got}), ["active", "filter", "input"])
        self.assertTrue(all(p.check == "glsl-reserved" for p in got))

    def test_glsl_keywords_by_version(self):
        # GLSL 4.2+/4.3 keywords (image load/store, SSBOs, shared) are the language in a #version 430 shader.
        self.assertEqual(found("assets/shaders/compute430.comp"), [])
        # The same words are names in an older shader, and other reserved words are still flagged.
        got = problems("assets/shaders/old330.comp")
        self.assertEqual(sorted({p.msg.split("`")[1] for p in got}), ["active", "buffer", "readonly", "shared"])

    def test_numbered_name(self):
        self.assertEqual(found("src/system/GoodSys2.cpp"), [("numbered-name", 1)])
        self.assertEqual(found("src/util/Vec2Math.h"), [])
        self.assertEqual(found("src/util/Utf8.h"), [])


class Size(TempProject):
    def test_limits(self):
        self.write("src/system/OkSys.cpp", "x;\n" * 1500)
        self.write("src/system/BigSys.cpp", "x;\n" * 1501)
        self.write("src/system/BigSys.h", "x;\n" * 401)
        cfg = archlint.load_config(self.root)
        self.assertEqual(archlint.file_problems(self.root, "src/system/OkSys.cpp", cfg, {}), [])
        self.assertEqual([p.check for p in archlint.file_problems(self.root, "src/system/BigSys.cpp", cfg, {})],
                         ["size"])
        self.assertEqual([p.check for p in archlint.file_problems(self.root, "src/system/BigSys.h", cfg, {})],
                         ["size"])

    def test_baseline_margin(self):
        base = {"src/system/OldSys.cpp": {"lines": 2000}}
        cfg = archlint.load_config(self.root)
        self.write("src/system/OldSys.cpp", "x;\n" * 2050)       # 2000 + max(50, 2%=40)
        self.assertEqual(archlint.file_problems(self.root, "src/system/OldSys.cpp", cfg, base), [])
        self.write("src/system/OldSys.cpp", "x;\n" * 2051)
        got = archlint.file_problems(self.root, "src/system/OldSys.cpp", cfg, base)
        self.assertEqual([p.check for p in got], ["size"])
        self.assertIn("may grow only to 2050", got[0].msg)

    def test_config_limits(self):
        self.write("archlint.json", json.dumps({"limits": {".cpp": 10}}))
        self.write("src/system/ASys.cpp", "x;\n" * 11)
        cfg = archlint.load_config(self.root)
        self.assertEqual(cfg["limits"][".h"], 400)   # defaults kept
        self.assertEqual([p.check for p in archlint.file_problems(self.root, "src/system/ASys.cpp", cfg, {})],
                         ["size"])


UI_FILE = "#include \"npch.h\"\nvoid ASys::Build()\n{\n\tUi::Begin(nullptr);\n\tUi::End();\n}\n"


class Baseline(TempProject):
    def test_counts_allow_old_breaks_only(self):
        self.write("src/system/ASys.cpp", UI_FILE)
        cfg = archlint.load_config(self.root)
        base = {"src/system/ASys.cpp": {"ui-call": 2}}
        self.assertEqual(archlint.file_problems(self.root, "src/system/ASys.cpp", cfg, base), [])
        self.write("src/system/ASys.cpp", UI_FILE.replace("\tUi::End", "\tUi::Text(\"x\");\n\tUi::End"))
        got = archlint.file_problems(self.root, "src/system/ASys.cpp", cfg, base)
        self.assertTrue(got and all(p.check == "ui-call" for p in got))
        self.assertIn("baseline allows 2", got[0].msg)

    def test_git_points_at_the_new_line(self):
        self.write("src/system/ASys.cpp", UI_FILE)
        self.git_init()
        cfg = archlint.load_config(self.root)
        base = {"src/system/ASys.cpp": {"ui-call": 2}}
        self.write("src/system/ASys.cpp", UI_FILE.replace("\tUi::End", "\tUi::Text(\"x\");\n\tUi::End"))
        got = archlint.file_problems(self.root, "src/system/ASys.cpp", cfg, base)
        self.assertEqual([(p.check, p.line) for p in got], [("ui-call", 5)])

    def test_init_then_clean_then_update_only_lowers(self):
        self.write("src/system/ASys.cpp", UI_FILE)
        self.write("src/system/BigSys.cpp", "x;\n" * 1600)
        r = run(["--init-baseline"], cwd=self.root)
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(os.path.join(self.root, "archlint_baseline.json")) as f:
            files = json.load(f)["files"]
        self.assertEqual(files, {"src/system/ASys.cpp": {"ui-call": 2}, "src/system/BigSys.cpp": {"lines": 1600}})
        r = run([os.path.join(self.root, "src", "system", n) for n in ("ASys.cpp", "BigSys.cpp")])
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))
        # One Ui call gone, the big file grew: update lowers the first, never raises the second.
        self.write("src/system/ASys.cpp", UI_FILE.replace("\tUi::End();\n", ""))
        self.write("src/system/BigSys.cpp", "x;\n" * 1620)
        run(["--update-baseline"], cwd=self.root)
        with open(os.path.join(self.root, "archlint_baseline.json")) as f:
            files = json.load(f)["files"]
        self.assertEqual(files, {"src/system/ASys.cpp": {"ui-call": 1}, "src/system/BigSys.cpp": {"lines": 1600}})
        # Fixed entirely: the entry goes.
        self.write("src/system/ASys.cpp", "void f();\n")
        run(["--update-baseline"], cwd=self.root)
        with open(os.path.join(self.root, "archlint_baseline.json")) as f:
            self.assertNotIn("src/system/ASys.cpp", json.load(f)["files"])


class HookMode(TempProject):
    def test_hook_reports_with_exit_2(self):
        path = self.write("src/system/ASys.cpp", UI_FILE)
        r = run(["--hook"], {"hook_event_name": "PostToolUse", "tool_name": "Edit",
                             "tool_input": {"file_path": path}, "cwd": self.root})
        self.assertEqual(r.returncode, 2)
        self.assertEqual(r.stdout, "")
        self.assertIn("src/system/ASys.cpp:4: Ui:: call outside a UI file", r.stderr)
        self.assertIn("(ui.md)", r.stderr)

    def test_hook_quiet_when_clean(self):
        path = self.write("src/system/ASysUi.cpp", UI_FILE)
        r = run(["--hook"], {"tool_input": {"file_path": path}})
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))

    def test_hook_ignores_files_outside_checked_folders(self):
        path = self.write("docs/notes.cpp", UI_FILE)
        r = run(["--hook"], {"tool_input": {"file_path": path}})
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))

    def test_no_config_no_check(self):
        os.remove(os.path.join(self.root, "archlint.json"))
        path = self.write("src/system/ASys.cpp", UI_FILE)
        r = run(["--hook"], {"tool_input": {"file_path": path}})
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))

    def test_exempt(self):
        self.write("archlint.json", json.dumps({"exempt": {"ui-call": ["src/system/ASys.cpp"]}}))
        path = self.write("src/system/ASys.cpp", UI_FILE)
        r = run(["--hook"], {"tool_input": {"file_path": path}})
        self.assertEqual((r.returncode, r.stderr), (0, ""))

    def test_speed(self):
        body = "void ASys::F%d()\n{\n\tint x = %d;\n\tx += 1;\n}\n"
        path = self.write("src/system/HugeSys.cpp", "".join(body % (i, i) for i in range(4000)))  # 20,000 lines
        self.write("archlint_baseline.json", json.dumps({"files": {"src/system/HugeSys.cpp": {"lines": 20000}}}))
        start = time.time()
        r = run(["--hook"], {"tool_input": {"file_path": path}})
        took = time.time() - start
        self.assertEqual((r.returncode, r.stderr), (0, ""))
        self.assertLess(took, 1.0)


VCXPROJ = """<Project>
  <ItemGroup>
    <ClCompile Include="src\\system\\ASys.cpp" />
    <ClInclude Include="src\\system\\ASys.h" />
  </ItemGroup>
</Project>
"""


class ChangedMode(TempProject):
    def setUp(self):
        super().setUp()
        self.write("game.vcxproj", VCXPROJ)
        self.write("src/system/ASys.cpp", "void f();\n")
        self.write("src/system/ASys.h", "#pragma once\n")
        self.git_init()

    def changed(self, data=None):
        return run(["--changed"], data if data is not None else {"hook_event_name": "Stop", "cwd": self.root,
                                                                  "stop_hook_active": False})

    def test_clean(self):
        self.write("src/system/ASys.cpp", "void f();\nvoid g();\n")
        r = self.changed()
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))

    def test_new_file_not_in_vcxproj(self):
        self.write("src/system/BSys.cpp", "void f();\n")
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("src/system/BSys.cpp:1: not listed in game.vcxproj", r.stderr)
        self.write("game.vcxproj", VCXPROJ.replace('<ClCompile Include="src\\system\\ASys.cpp" />',
                                                   '<ClCompile Include="src\\system\\ASys.cpp" />\n'
                                                   '    <ClCompile Include="src\\system\\BSys.cpp" />'))
        r = self.changed()
        self.assertEqual((r.returncode, r.stderr), (0, ""))

    def test_changed_files_get_file_checks(self):
        self.write("src/system/ASys.cpp", UI_FILE)
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("ASys.cpp:4: Ui::", r.stderr)

    def test_stop_hook_active_never_loops(self):
        self.write("src/system/ASys.cpp", UI_FILE)
        r = self.changed({"cwd": self.root, "stop_hook_active": True})
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))

    def test_rule_copies_warn_never_block(self):
        master = os.path.join(self.root, "master_rules")
        self.write("master_rules/systems.md", "---\npaths:\n  - src/system/**\n---\n# Systems\nRule.\n")
        self.write("master_rules/ui.md", "# UI\n")
        self.write("archlint.json", json.dumps({"rules_master": master}))
        # In sync: identical, or with one added line (the "this is a copy" note).
        self.write(".claude/rules/sandcastle/systems.md",
                   "---\npaths:\n  - src/system/**\n---\n<!-- copy of master_rules/systems.md -->\n# Systems\nRule.\n")
        self.write(".claude/rules/sandcastle/ui.md", "# UI\n")
        r = self.changed()
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))
        # Drifted, missing and orphaned copies: a warning on stdout, exit 0.
        self.write(".claude/rules/sandcastle/systems.md", "# Systems\nOld rule.\n")
        os.remove(os.path.join(self.root, ".claude/rules/sandcastle/ui.md"))
        self.write(".claude/rules/sandcastle/gone.md", "x\n")
        r = self.changed()
        self.assertEqual((r.returncode, r.stderr), (0, ""))
        msg = json.loads(r.stdout)["systemMessage"]
        self.assertIn("systems.md: differs", msg)
        self.assertIn("ui.md: missing", msg)
        self.assertIn("gone.md: its master is gone", msg)


# A game check script following the contract (README, "A game's own checks"): flags any changed file holding
# "BAD", and writes the arguments it got to args.json so the tests can see them.
GAME_CHECK = """import json, os, sys
args = sys.argv[1:]
with open("args.json", "w") as f:
    json.dump({"args": args, "cwd": os.getcwd(), "root": os.environ.get("ARCHLINT_ROOT")}, f)
files = args[args.index("--changed") + 1:]
bad = []
for r in files:
    with open(r, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            if "BAD" in line:
                bad.append("%s:%d: BAD is not allowed (palette.md)" % (r, n))
for b in bad:
    print(b, file=sys.stderr)
sys.exit(2 if bad else 0)
"""


class GameChecks(TempProject):
    def setUp(self):
        super().setUp()
        self.write("game.vcxproj", VCXPROJ.replace("ASys", "XSys"))
        self.write("tools/game_lint.py", GAME_CHECK)
        self.write("archlint.json", json.dumps({"checks": ["tools/game_lint.py"]}))
        self.git_init()

    def changed(self):
        return run(["--changed"], {"hook_event_name": "Stop", "cwd": self.root, "stop_hook_active": False})

    def ran_with(self):
        with open(os.path.join(self.root, "args.json")) as f:
            return json.load(f)

    def test_clean_runs_with_changed_files(self):
        self.write("src/system/XSys.cpp", "void f();\n")
        r = self.changed()
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))
        got = self.ran_with()
        self.assertEqual(got["args"], ["--changed", "src/system/XSys.cpp"])
        self.assertEqual(os.path.normcase(got["cwd"]), os.path.normcase(self.root))
        self.assertEqual(os.path.normcase(got["root"]), os.path.normcase(self.root))

    def test_problems_reported_like_its_own(self):
        self.write("src/system/XSys.cpp", "void f();\n// BAD\n")
        self.write("assets/levels/a.json", "{}\n")
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("src/system/XSys.cpp:2: BAD is not allowed (palette.md)", r.stderr)
        self.assertTrue(r.stderr.startswith("archlint:\n"))
        # Every changed file goes to the script, not only the ones archlint checks itself.
        self.assertIn("assets/levels/a.json", self.ran_with()["args"])

    def test_alongside_builtin_problems(self):
        self.write("src/system/XSys.cpp", UI_FILE + "// BAD\n")
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("(ui.md)", r.stderr)
        self.assertIn("BAD is not allowed", r.stderr)

    def test_nothing_changed_nothing_runs(self):
        r = self.changed()
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))
        self.assertFalse(os.path.exists(os.path.join(self.root, "args.json")))

    def test_args_and_ignore(self):
        self.write("archlint.json", json.dumps({"checks": [{"script": "tools/game_lint.py", "args": ["--quick"]}],
                                                "ignore": ["assets/**"]}))
        git(self.root, "commit", "-qam", "cfg")
        self.write("src/system/XSys.cpp", "void f();\n")
        self.write("assets/levels/a.json", "BAD\n")
        r = self.changed()
        self.assertEqual((r.returncode, r.stderr), (0, ""))
        self.assertEqual(self.ran_with()["args"], ["--quick", "--changed", "src/system/XSys.cpp"])

    def assert_warns_only(self, r, *parts):
        self.assertEqual((r.returncode, r.stderr), (0, ""))
        msg = json.loads(r.stdout)["systemMessage"]
        self.assertEqual(msg.count("could not run"), 1)
        for part in parts:
            self.assertIn(part, msg)
        return msg

    def test_missing_script_warns_never_blocks(self):
        self.write("archlint.json", json.dumps({"checks": ["tools/nope.py"]}))
        self.write("src/system/XSys.cpp", "void f();\n")
        self.assert_warns_only(self.changed(), "tools/nope.py", "not found")

    def test_crash_warns_never_blocks(self):
        self.write("tools/game_lint.py", "import sys\nraise RuntimeError('boom')\n")
        self.write("src/system/XSys.cpp", "// BAD\n")
        self.assert_warns_only(self.changed(), "exit 1", "RuntimeError: boom")

    def test_crash_keeps_builtin_problems(self):
        self.write("tools/game_lint.py", "import sys\nsys.exit(3)\n")
        self.write("src/system/XSys.cpp", UI_FILE)
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("(ui.md)", r.stderr)
        self.assertIn("could not run (exit 3: no output)", r.stderr)

    def test_timeout_warns(self):
        self.write("tools/game_lint.py", "import time\ntime.sleep(10)\n")
        self.write("archlint.json", json.dumps({"checks": [{"script": "tools/game_lint.py", "timeout": 1}]}))
        self.write("src/system/XSys.cpp", "void f();\n")
        self.assert_warns_only(self.changed(), "timed out after 1s")

    def test_bad_entry_warns(self):
        self.write("archlint.json", json.dumps({"checks": [42, "tools/game_lint.py"]}))
        self.write("src/system/XSys.cpp", "// BAD\n")
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("BAD is not allowed", r.stderr)
        self.assertIn("isn't a script path", r.stderr)

    def test_exit_2_without_output(self):
        self.write("tools/game_lint.py", "import sys\nsys.exit(2)\n")
        self.write("src/system/XSys.cpp", "void f();\n")
        r = self.changed()
        self.assertEqual(r.returncode, 2)
        self.assertIn("tools/game_lint.py: reported problems but printed none", r.stderr)

    def test_manual_run_and_hook(self):
        path = self.write("src/system/XSys.cpp", "// BAD\n")
        r = run([path])
        self.assertEqual(r.returncode, 2)
        self.assertIn("src/system/XSys.cpp:1: BAD", r.stderr)
        # The per-edit hook runs only the built-in checks: the scripts run at Stop.
        r = run(["--hook"], {"tool_input": {"file_path": path}})
        self.assertEqual((r.returncode, r.stderr), (0, ""))

    def test_no_checks_entry_never_runs_anything(self):
        self.write("archlint.json", "{}")
        self.write("src/system/XSys.cpp", "// BAD\n")
        r = self.changed()
        self.assertEqual((r.returncode, r.stdout, r.stderr), (0, "", ""))
        self.assertFalse(os.path.exists(os.path.join(self.root, "args.json")))

    def test_chunks_long_file_lists(self):
        old = archlint.GAME_CHECK_MAX_CMDLINE
        archlint.GAME_CHECK_MAX_CMDLINE = 40
        try:
            self.assertEqual(archlint.chunk_files(["a" * 15, "b" * 15, "c" * 15]), [["a" * 15, "b" * 15], ["c" * 15]])
        finally:
            archlint.GAME_CHECK_MAX_CMDLINE = old


if __name__ == "__main__":
    unittest.main(verbosity=1)
