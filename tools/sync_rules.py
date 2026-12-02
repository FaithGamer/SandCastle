"""Give a SandCastle game the shared rules and the Claude Code hooks.

    python C:/dev/SandCastle/tools/sync_rules.py <project folder>

- Copies the master rules (`rules/*.md` at the SandCastle repo root) into `<project>/.claude/rules/sandcastle/`,
  each with one added line saying it is a copy and where its master is (after the `paths:` frontmatter, so Claude
  Code still reads it; line 1 when there is none). Removes copies whose master is gone. Never touches anything else
  under `.claude/rules/` (feature notes live in `.claude/rules/features/`).
- Writes or merges `<project>/.claude/settings.json` (the shared one, not `settings.local.json`): the archlint
  hooks (PostToolUse on Edit|Write: `--hook`; Stop: `--changed`) and a permission allowlist for running archlint,
  compile_check.py, worktree_setup.py and sync_rules.py. Every setting already there is kept; an older archlint
  hook (another SandCastle path) is replaced, not doubled.

Safe to run again: it only rewrites what changed and prints what it did. Exit 1 on an error.
"""
import argparse
import json
import os
import sys

TOOLS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TOOLS)
MASTER_DIR = os.path.join(REPO, "rules")
COPY_DIR = os.path.join(".claude", "rules", "sandcastle")


def fwd(path):
    return path.replace("\\", "/")


def tool_path(*parts):
    return fwd(os.path.join(TOOLS, *parts))


ARCHLINT = tool_path("archlint", "archlint.py")
HOOK_CMD = "python %s --hook" % ARCHLINT
STOP_CMD = "python %s --changed" % ARCHLINT
SCRIPTS = [ARCHLINT, tool_path("compile_check.py"), tool_path("worktree_setup.py"), tool_path("sync_rules.py")]


def allow_rules():
    """Bash prefix rules for each script, with forward and back slashes (CLAUDE.md writes Windows paths)."""
    out = []
    for s in SCRIPTS:
        for p in (s, s.replace("/", "\\")):
            out.append("Bash(python %s:*)" % p)
    return out


# ---------------------------------------------------------------------------------------------------------------
# Rule copies

def copy_note(name):
    master = os.path.join(MASTER_DIR, name)
    return ("> Copy of the master `%s`, written by `sync_rules.py`. Never edit it here: edit the master, then run "
            "`python %s <this project>`." % (master, tool_path("sync_rules.py")))


def make_copy(text, name):
    """The master text with the copy note added: after the frontmatter if it has one, else on line 1."""
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    at = 0
    if lines and lines[0].strip() == "---":
        for i in range(1, len(lines)):
            if lines[i].strip() == "---":
                at = i + 1
                break
    lines.insert(at, copy_note(name))
    return nl.join(lines)


def read(path):
    with open(path, "r", encoding="utf-8", newline="") as f:
        return f.read()


def write(path, text):
    with open(path, "w", encoding="utf-8", newline="") as f:
        f.write(text)


def sync_rules(project):
    if not os.path.isdir(MASTER_DIR):
        raise RuntimeError("no master rules folder at %s" % MASTER_DIR)
    dest = os.path.join(project, COPY_DIR)
    os.makedirs(dest, exist_ok=True)
    masters = sorted(n for n in os.listdir(MASTER_DIR) if n.endswith(".md"))
    done = []
    for name in masters:
        want = make_copy(read(os.path.join(MASTER_DIR, name)), name)
        path = os.path.join(dest, name)
        old = read(path) if os.path.exists(path) else None
        if old != want:
            write(path, want)
            done.append("%s %s" % ("updated" if old is not None else "added", name))
    for name in sorted(os.listdir(dest)):
        if name.endswith(".md") and name not in masters:
            os.remove(os.path.join(dest, name))
            done.append("removed %s (its master is gone)" % name)
    return done


# ---------------------------------------------------------------------------------------------------------------
# settings.json

def is_archlint(cmd, flag):
    return "archlint.py" in cmd and flag in cmd.split()


def merge_hook(hooks, event, matcher, cmd, flag):
    """Put our hook command in `hooks[event]`, replacing an older archlint one with the same flag."""
    entries = hooks.setdefault(event, [])
    found = False
    for entry in entries:
        kept = []
        for h in entry.get("hooks", []):
            c = h.get("command", "") if isinstance(h, dict) else ""
            if is_archlint(c, flag):
                if found:
                    continue  # a duplicate: drop it
                found = True
                h = dict(h, type="command", command=cmd)
            kept.append(h)
        entry["hooks"] = kept
    hooks[event] = [e for e in entries if e.get("hooks")]
    if not found:
        entry = {"hooks": [{"type": "command", "command": cmd}]}
        if matcher:
            entry = {"matcher": matcher, **entry}
        hooks[event].append(entry)


def merge_settings(project):
    path = os.path.join(project, ".claude", "settings.json")
    old_text = None
    data = {}
    if os.path.exists(path):
        old_text = read(path)
        if old_text.strip():
            try:
                data = json.loads(old_text)
            except ValueError as e:
                raise RuntimeError("%s is not valid JSON (%s): fix it, then run again" % (path, e))
        if not isinstance(data, dict):
            raise RuntimeError("%s is not a JSON object" % path)

    hooks = data.setdefault("hooks", {})
    merge_hook(hooks, "PostToolUse", "Edit|Write", HOOK_CMD, "--hook")
    merge_hook(hooks, "Stop", None, STOP_CMD, "--changed")

    perms = data.setdefault("permissions", {})
    allow = perms.setdefault("allow", [])
    # Drop allow rules for these scripts at another SandCastle path, then add ours.
    names = [os.path.basename(s) for s in SCRIPTS]
    want = allow_rules()
    allow[:] = [r for r in allow if r in want or not any(
        isinstance(r, str) and r.startswith("Bash(") and n in r and "SandCastle" in r for n in names)]
    for r in want:
        if r not in allow:
            allow.append(r)

    text = json.dumps(data, indent=2, ensure_ascii=False) + "\n"
    if text == old_text:
        return []
    os.makedirs(os.path.dirname(path), exist_ok=True)
    write(path, text)
    return ["%s .claude/settings.json" % ("updated" if old_text is not None else "wrote")]


def main():
    ap = argparse.ArgumentParser(description="Copy the SandCastle rules and hooks into a game project.")
    ap.add_argument("project", help="the game's root folder")
    args = ap.parse_args()
    project = os.path.abspath(args.project)
    if not os.path.isdir(project):
        sys.exit("sync_rules: no folder %s" % project)
    if os.path.normcase(project) == os.path.normcase(REPO):
        sys.exit("sync_rules: that is the SandCastle repo itself; give a game's folder")
    try:
        done = sync_rules(project) + merge_settings(project)
    except (OSError, RuntimeError) as e:
        sys.exit("sync_rules: %s" % e)
    if not os.path.exists(os.path.join(project, "archlint.json")):
        print("note: no archlint.json at the project root, so archlint skips this project")
    print("\n".join(done) if done else "up to date")


if __name__ == "__main__":
    main()
