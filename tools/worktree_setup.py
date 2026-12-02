"""Link the folders a worktree needs that aren't in git (Windows junctions to the main checkout).

Run from inside a git worktree (any folder in it):
    python C:/dev/SandCastle/tools/worktree_setup.py            make the links
    python C:/dev/SandCastle/tools/worktree_setup.py --remove   take them away (targets untouched)

The list comes from `worktree.json` at the project root:
    {"links": ["art", "assets/audio"]}
Each path is relative to the root; the link in the worktree points at the same path in the main checkout
(found with `git worktree list`). A link already there is left as it is.
"""
import argparse
import json
import os
import subprocess
import sys


def git(args, cwd):
    out = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if out.returncode != 0:
        sys.exit(f"worktree_setup: git {' '.join(args)} failed: {out.stderr.strip()}")
    return out.stdout


def norm(path):
    return os.path.normcase(os.path.abspath(path))


def is_link(path):
    """True for a junction or a symlink (never follows it)."""
    return os.path.isjunction(path) or os.path.islink(path)


def link_target(path):
    try:
        target = os.readlink(path)
    except OSError:
        return None
    if target.startswith("\\\\?\\"):
        target = target[4:]
    return target


def main():
    parser = argparse.ArgumentParser(description="Link a worktree's untracked folders to the main checkout.")
    parser.add_argument("--remove", action="store_true", help="remove the links (never their targets)")
    args = parser.parse_args()

    root = os.path.normpath(git(["rev-parse", "--show-toplevel"], os.getcwd()).strip())
    main_checkout = None
    for line in git(["worktree", "list", "--porcelain"], root).splitlines():
        if line.startswith("worktree "):
            main_checkout = os.path.normpath(line[len("worktree "):].strip())
            break
    if main_checkout is None:
        sys.exit("worktree_setup: no main checkout in `git worktree list`")
    if norm(root) == norm(main_checkout):
        sys.exit(f"worktree_setup: {root} is the main checkout; run this from inside a worktree")

    config = os.path.join(root, "worktree.json")
    if not os.path.isfile(config):
        print("worktree_setup: no worktree.json at the project root: nothing to link")
        return 0
    with open(config, encoding="utf-8") as f:
        links = json.load(f).get("links", [])

    failed = False
    for rel in links:
        rel = rel.replace("/", os.sep).strip(os.sep)
        link = os.path.join(root, rel)
        target = os.path.join(main_checkout, rel)

        if args.remove:
            if not os.path.lexists(link):
                print(f"  {rel}: no link")
            elif is_link(link):
                # rmdir on a junction removes the link only, never what it points to.
                r = subprocess.run(["cmd", "/c", "rmdir", link], capture_output=True, text=True)
                if r.returncode != 0 or os.path.lexists(link):
                    print(f"  {rel}: could not remove the link: {r.stderr.strip()}")
                    failed = True
                else:
                    print(f"  {rel}: link removed")
            else:
                print(f"  {rel}: a real folder, not a link: left alone")
            continue

        if is_link(link):
            current = link_target(link)
            if current and norm(current) != norm(target):
                print(f"  {rel}: already a link, to {current} (not {target}): left alone")
            else:
                print(f"  {rel}: already linked")
            continue
        if os.path.lexists(link):
            print(f"  {rel}: a real folder or file is already there: left alone")
            failed = True
            continue
        if not os.path.isdir(target):
            print(f"  {rel}: {target} doesn't exist in the main checkout: skipped")
            failed = True
            continue
        os.makedirs(os.path.dirname(link), exist_ok=True)
        r = subprocess.run(["cmd", "/c", "mklink", "/J", link, target], capture_output=True, text=True)
        if r.returncode != 0:
            print(f"  {rel}: mklink failed: {(r.stdout + r.stderr).strip()}")
            failed = True
        else:
            print(f"  {rel} -> {target}")

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
