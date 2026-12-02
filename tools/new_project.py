"""Make a new SandCastle game from the scaffold. Used by `New SandCastle Project.pyw` (the window) at the repo root.

    python C:/dev/SandCastle/tools/new_project.py <name> [--dest C:/dev] [--no-codespeak]

Steps (each one stops everything on a failure, and nothing made is deleted):
  1. Copy `scaffold/` to `<dest>/<name>`, filling `{{PROJECT}}`, `{{SANDCASTLE}}` (this repo) and `{{GUID}}` (new).
  2. Run sync_rules on it (the shared rule copies and `.claude/settings.json`).
  3. Optionally adopt the CodeSpeak workflow (`C:/dev/codespeak`), then move the scaffold's worktree and
     compile-check lines into the workflow's "Worktrees" part.
  4. `git init` and a first commit.
Standard library only.
"""
import argparse
import keyword
import os
import re
import subprocess
import sys
import uuid

TOOLS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TOOLS)
SCAFFOLD = os.path.join(REPO, "scaffold")
CODESPEAK = r"C:\dev\codespeak"
DEFAULT_DEST = r"C:\dev"

NAME = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")
MAX_NAME = 64
RESERVED = {"con", "prn", "aux", "nul"} | {"com%d" % i for i in range(1, 10)} | {"lpt%d" % i for i in range(1, 10)}
CPP_KEYWORDS = set("""alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t
char32_t class compl concept const consteval constexpr constinit const_cast continue co_await co_return co_yield
decltype default delete do double dynamic_cast else enum explicit export extern false float for friend goto if inline
int long mutable namespace new noexcept not not_eq nullptr operator or or_eq private protected public register
reinterpret_cast requires return short signed sizeof static static_assert static_cast struct switch template this
thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while xor
xor_eq""".split())
# Projects names used by the engine itself: the solution would hold two projects of the same name.
TAKEN = {"sandcastle", "tests"}

# Windows: no console window flashing for git.
NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)

STEPS = ["Copy the scaffold", "Sync the rules", "Set up the CodeSpeak workflow", "git init and first commit"]


class StepError(Exception):
    def __init__(self, step, msg):
        super().__init__("%s: %s" % (step, msg))
        self.step = step
        self.msg = msg


# ---------------------------------------------------------------------------------------------------------------
# Checks

def name_problem(name):
    """Why `name` can't be a project name, or None."""
    if not name:
        return "Give the project a name."
    if len(name) > MAX_NAME:
        return "The name is too long (at most %d characters)." % MAX_NAME
    if not NAME.match(name):
        return ("The name must start with a letter or _ and hold only letters, digits and _ "
                "(it becomes the folder, the .vcxproj and the .exe).")
    if name.lower() in RESERVED:
        return "%s is a name Windows reserves for a device." % name
    if name in CPP_KEYWORDS or keyword.iskeyword(name):
        return "%s is a C++ keyword." % name
    if name.lower() in TAKEN:
        return "%s is already a project in the engine's solution." % name
    return None


def target_problem(dest, name):
    """Why `<dest>/<name>` can't be made, or None. An existing empty folder is fine."""
    if not dest:
        return "Pick a destination folder."
    if not os.path.isdir(dest):
        return "The destination folder %s doesn't exist." % dest
    target = os.path.abspath(os.path.join(dest, name))
    repo = os.path.normcase(os.path.abspath(REPO))
    t = os.path.normcase(target)
    if t == repo or t.startswith(repo + os.sep):
        return "The project can't go inside the SandCastle repo (%s)." % REPO
    if os.path.exists(target):
        if not os.path.isdir(target):
            return "%s exists and is a file." % target
        if os.listdir(target):
            return "%s exists and isn't empty." % target
    return None


def codespeak_workflow(root=None):
    """CodeSpeak's workflow module, or None if CodeSpeak isn't there."""
    root = root or CODESPEAK
    if not os.path.isfile(os.path.join(root, "codespeak", "workflow.py")):
        return None
    if root not in sys.path:
        sys.path.insert(0, root)
    try:
        from codespeak import workflow
    except Exception:  # noqa: BLE001  (a broken CodeSpeak counts as no CodeSpeak)
        return None
    return workflow


# ---------------------------------------------------------------------------------------------------------------
# Step 1: copy and fill

def fill(text, values):
    # Plain replaces, `{{GUID}}` inside the vcxproj's `{{{GUID}}}` included (a regex can trip on the triple brace).
    for key, value in values.items():
        text = text.replace("{{%s}}" % key, value)
    return text


def fill_bytes(data, values):
    """The file's bytes with the placeholders filled; binary files (a NUL byte, or not UTF-8) as they are."""
    if b"\0" in data or b"{{" not in data:
        return data
    try:
        text = data.decode("utf-8")
    except UnicodeDecodeError:
        return data
    return fill(text, values).encode("utf-8")


def copy_scaffold(target, values, scaffold=SCAFFOLD):
    """Copies the scaffold into target (made, or existing and empty), filling names and contents. Returns the count."""
    if not os.path.isdir(scaffold):
        raise RuntimeError("no scaffold at %s" % scaffold)
    os.makedirs(target, exist_ok=True)
    count = 0
    for here, dirs, files in os.walk(scaffold):
        dirs.sort()
        rel = os.path.relpath(here, scaffold)
        out_dir = target if rel == "." else os.path.join(target, fill(rel, values))
        os.makedirs(out_dir, exist_ok=True)
        for f in sorted(files):
            with open(os.path.join(here, f), "rb") as src:
                data = src.read()
            # Like Visual Studio: the GUID in lower case in the .slnx, upper case in the .vcxproj.
            vals = dict(values, GUID=values["GUID"].upper()) if f.endswith(".vcxproj") else values
            with open(os.path.join(out_dir, fill(f, values)), "xb") as dst:
                dst.write(fill_bytes(data, vals))
            count += 1
    return count


# ---------------------------------------------------------------------------------------------------------------
# Step 3: CodeSpeak

def _bullet(lines, start):
    """The "- " bullet starting at lines[start], with its continuation lines (indented)."""
    end = start + 1
    while end < len(lines) and lines[end].startswith("  ") and lines[end].strip():
        end += 1
    return lines[start:end]


def move_worktree_lines(path, to_fill):
    """Replaces the workflow's "(To fill in ...)" line in CLAUDE.md with the scaffold's worktree and compile-check
    bullets, taken out of the scaffold's own "Worktrees and building" part. Returns a problem line, or None."""
    with open(path, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    if to_fill not in lines:
        return "CLAUDE.md has no \"(To fill in ...)\" line: its Worktrees part is left as it is"
    moved = []
    for prefix in ("- In a new worktree, run ", "- Before reporting, run "):
        at = next((i for i, l in enumerate(lines) if l.startswith(prefix)), None)
        if at is None:
            return "CLAUDE.md has no line starting %r: fill the Worktrees part by hand" % prefix
        bullet = _bullet(lines, at)
        del lines[at:at + len(bullet)]
        moved += bullet
    at = lines.index(to_fill)
    lines[at:at + 1] = ["- Nothing to link: every folder a worker needs is in git (`worktree.json` lists none yet)."] + moved
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(nl.join(lines))
    return None


# ---------------------------------------------------------------------------------------------------------------
# Step 4: git

def git(args, cwd):
    r = subprocess.run(["git"] + args, cwd=cwd, capture_output=True, text=True, creationflags=NO_WINDOW)
    if r.returncode != 0:
        raise RuntimeError("git %s: %s" % (" ".join(args), (r.stderr or r.stdout).strip()))
    return r.stdout.strip()


def sandcastle_commit():
    try:
        return git(["rev-parse", "--short", "HEAD"], REPO)
    except (OSError, RuntimeError):
        return "(unknown commit)"


# ---------------------------------------------------------------------------------------------------------------
# Open in Visual Studio (the latest one, whatever Windows' .slnx association says)

VSWHERE = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                       "Microsoft Visual Studio", "Installer", "vswhere.exe")


def find_devenv(vswhere=VSWHERE, run=subprocess.run):
    """Returns (devenv path, None), or (None, problem) when vswhere or devenv isn't found."""
    if not os.path.isfile(vswhere):
        return None, "vswhere isn't found (%s): is Visual Studio installed?" % vswhere
    try:
        out = run([vswhere, "-latest", "-prerelease", "-products", "*", "-property", "productPath"],
                  capture_output=True, text=True)
    except OSError as e:
        return None, "vswhere failed: %s" % e
    paths = [p.strip() for p in (out.stdout or "").splitlines() if p.strip()]
    if not paths:
        return None, "vswhere found no Visual Studio."
    if not os.path.isfile(paths[0]):
        return None, "devenv.exe isn't found (%s)." % paths[0]
    return paths[0], None


def open_in_vs(sln, find=find_devenv, popen=subprocess.Popen):
    """Opens `sln` in the latest Visual Studio. Returns a line for the box."""
    devenv, problem = find()
    if problem:
        return "Can't open in Visual Studio: %s" % problem
    if not os.path.isfile(sln):
        return "Can't open in Visual Studio: %s isn't there." % sln
    try:
        popen([devenv, sln])
    except OSError as e:
        return "Can't open in Visual Studio: %s" % e
    return "Opening %s in %s." % (sln, devenv)


# ---------------------------------------------------------------------------------------------------------------
# All steps

def create(name, dest, codespeak=True, say=print):
    """Makes the project. `say(line)` reports progress. Returns the project folder. Raises StepError on a failure."""
    problem = name_problem(name) or target_problem(dest, name)
    if problem:
        raise StepError("Check", problem)
    target = os.path.abspath(os.path.join(dest, name))
    values = {"PROJECT": name, "SANDCASTLE": os.path.normpath(REPO), "GUID": str(uuid.uuid4())}

    step = STEPS[0]
    try:
        n = copy_scaffold(target, values)
    except (OSError, RuntimeError) as e:
        raise StepError(step, str(e))
    say("1. Copied the scaffold to %s (%d files)." % (target, n))

    step = STEPS[1]
    try:
        sys.path.insert(0, TOOLS)
        import sync_rules
        done = sync_rules.sync_rules(target) + sync_rules.merge_settings(target)
    except (OSError, RuntimeError, ImportError) as e:
        raise StepError(step, str(e))
    say("2. Synced the rules: %d rule copies, .claude/settings.json with the archlint hooks."
        % sum(1 for d in done if d.endswith(".md")))

    step = STEPS[2]
    if codespeak:
        workflow = codespeak_workflow()
        if workflow is None:
            raise StepError(step, "CodeSpeak isn't found at %s" % CODESPEAK)
        try:
            added, problems = workflow.adopt(target)
        except Exception as e:  # noqa: BLE001
            raise StepError(step, "workflow.adopt failed: %s" % e)
        say("3. CodeSpeak workflow: added %s." % (", ".join(added) or "nothing"))
        for p in problems:
            say("   CodeSpeak problem: %s" % p)
        try:
            p = move_worktree_lines(os.path.join(target, "CLAUDE.md"), workflow.TO_FILL)
        except (OSError, AttributeError) as e:
            raise StepError(step, "filling CLAUDE.md's Worktrees part: %s" % e)
        if p:
            say("   %s" % p)
        else:
            say("   Filled CLAUDE.md's Worktrees part (worktree_setup.py, compile_check.py).")
    else:
        say("3. CodeSpeak workflow: skipped.")

    step = STEPS[3]
    try:
        git(["init"], target)
        git(["add", "-A"], target)
        git(["add", "-f", os.path.join("art", "icon.ico")], target)  # art/ is ignored, the icon isn't
        msg = "New SandCastle project from SandCastle %s" % sandcastle_commit()
        git(["commit", "-q", "-m", msg], target)
    except (OSError, RuntimeError) as e:
        raise StepError(step, str(e))
    say("4. git init, first commit: \"%s\"." % msg)
    return target


def next_steps(name, target, codespeak):
    lines = [
        "Next steps:",
        "- Open %s in Visual Studio, pick Debug|x64, build and run (the engine builds with it)."
        % os.path.join(target, name + ".slnx"),
        "- Open %s in Claude Code once and accept the trust dialog: until then its .claude/settings.json "
        "(the archlint hooks and permissions) is ignored." % target,
    ]
    if codespeak:
        lines.append("- In CodeSpeak, start the planner for %s (and fill in project.md)." % name)
    return lines


def what_is_there(target):
    if not os.path.isdir(target):
        return "Nothing was made."
    return "What was made is still in %s (nothing was deleted): fix the problem, then empty or delete that folder " \
           "and create again." % target


def main():
    ap = argparse.ArgumentParser(description="Make a new SandCastle game from the scaffold.")
    ap.add_argument("name")
    ap.add_argument("--dest", default=DEFAULT_DEST)
    ap.add_argument("--no-codespeak", action="store_true")
    args = ap.parse_args()
    codespeak = not args.no_codespeak
    try:
        target = create(args.name, args.dest, codespeak)
    except StepError as e:
        print("Failed at \"%s\": %s" % (e.step, e.msg), file=sys.stderr)
        if e.step != "Check":
            print(what_is_there(os.path.join(args.dest, args.name)), file=sys.stderr)
        sys.exit(1)
    print("\n".join(next_steps(args.name, target, codespeak)))


if __name__ == "__main__":
    main()
