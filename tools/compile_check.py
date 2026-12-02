"""Compile only the given files of a SandCastle project (game or engine): compile, no link. Debug|x64.

    python C:/dev/SandCastle/tools/compile_check.py src/system/FooSys.cpp src/system/FooSys.h [-v]

- Finds MSBuild with vswhere and the project's .vcxproj (the nearest one above each file).
- A `.cpp` compiles as it is. A `.h` compiles the `.cpp` of the same name plus up to 5 `.cpp` that include it.
  Other files are ignored, so a hook can pass every changed file.
- Builds the precompiled header first when it's missing or older than its source or header (first run in a fresh
  worktree).
- Prints only errors and warnings, as file:line. Exit code 1 on any error, else 0. `-v` also prints what it compiles
  and how long it took.
"""
import argparse
import glob
import os
import re
import subprocess
import sys
import tempfile
import time
import xml.etree.ElementTree as ET

CONFIG, PLATFORM = "Debug", "x64"
MAX_INCLUDERS = 5
NS = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
SOURCE_EXT = {".cpp", ".cc", ".cxx", ".c"}
HEADER_EXT = {".h", ".hpp", ".hh", ".hxx", ".inl"}
# file(line[,col]): error|warning CODE: message [project]
DIAG = re.compile(r"^\s*(?P<file>.+?)\((?P<line>\d+)(?:,\d+)?\)\s*:\s*(?P<kind>(?:fatal )?error|warning)\s+"
                  r"(?P<msg>.*?)(?:\s+\[[^\]]+\.vcxproj\])?\s*$")
OTHER = re.compile(r"^\s*(?P<head>.*?)\s*:\s*(?P<kind>(?:fatal )?error|warning)\s+(?P<msg>.*?)"
                   r"(?:\s+\[[^\]]+\.vcxproj\])?\s*$")

verbose = False


def log(msg):
    if verbose:
        print(msg, flush=True)


def norm(path):
    return os.path.normcase(os.path.normpath(os.path.abspath(path)))


def find_msbuild():
    vswhere = os.path.join(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
                           "Microsoft Visual Studio", "Installer", "vswhere.exe")
    if not os.path.isfile(vswhere):
        sys.exit(f"compile_check: error: vswhere not found ({vswhere})")
    out = subprocess.run([vswhere, "-latest", "-prerelease", "-products", "*",
                          "-requires", "Microsoft.Component.MSBuild",
                          "-find", r"MSBuild\**\Bin\MSBuild.exe"], capture_output=True, text=True)
    paths = [p for p in out.stdout.splitlines() if p.strip()]
    if not paths:
        sys.exit("compile_check: error: MSBuild not found by vswhere")
    return paths[0]


def find_vcxproj(path):
    d = os.path.dirname(os.path.abspath(path))
    while True:
        projs = glob.glob(os.path.join(d, "*.vcxproj"))
        if len(projs) == 1:
            return projs[0]
        if len(projs) > 1:
            sys.exit(f"compile_check: error: several .vcxproj in {d}: pass --project")
        if os.path.isdir(os.path.join(d, ".git")) or os.path.isfile(os.path.join(d, ".git")):
            return None
        parent = os.path.dirname(d)
        if parent == d:
            return None
        d = parent


def find_solution_dir(proj):
    """The folder of the nearest .sln/.slnx above the project (what the IDE sets as SolutionDir)."""
    d = os.path.dirname(proj)
    while True:
        if glob.glob(os.path.join(d, "*.sln")) or glob.glob(os.path.join(d, "*.slnx")):
            return d
        if os.path.exists(os.path.join(d, ".git")):
            break
        parent = os.path.dirname(d)
        if parent == d:
            break
        d = parent
    return os.path.dirname(proj)


def applies(elem):
    cond = elem.get("Condition")
    if not cond:
        return True
    return f"'{CONFIG}|{PLATFORM}'" in cond.replace(" ", "")


class Project:
    def __init__(self, path):
        self.path = path
        self.dir = os.path.dirname(path)
        self.sources = []          # absolute paths of every ClCompile item
        self.pch_source = None     # the item that creates the PCH
        self.pch_header = None     # e.g. npch.h
        root = ET.parse(path).getroot()
        for group in root.findall("m:ItemDefinitionGroup", NS):
            if applies(group):
                for e in group.findall("m:ClCompile/m:PrecompiledHeaderFile", NS):
                    self.pch_header = e.text
        for item in root.findall("m:ItemGroup/m:ClCompile", NS):
            src = os.path.normpath(os.path.join(self.dir, item.get("Include")))
            self.sources.append(src)
            for e in item.findall("m:PrecompiledHeader", NS):
                if applies(e) and (e.text or "").strip() == "Create":
                    self.pch_source = src
                    for h in item.findall("m:PrecompiledHeaderFile", NS):
                        if applies(h):
                            self.pch_header = h.text
        self.by_norm = {norm(s): s for s in self.sources}

    def rel(self, path):
        return os.path.relpath(path, self.dir)


def msbuild_cmd(msbuild, proj, sln_dir, extra):
    return [msbuild, proj.path, "/nologo", "/v:q", "/clp:NoSummary;ForceNoAlign",
            f"/p:Configuration={CONFIG}", f"/p:Platform={PLATFORM}",
            f"/p:SolutionDir={sln_dir}{os.sep}", "/p:BuildProjectReferences=false", *extra]


def get_intdir(msbuild, proj, sln_dir):
    out = subprocess.run(msbuild_cmd(msbuild, proj, sln_dir, ["-getProperty:IntDir"]),
                         capture_output=True, text=True, cwd=proj.dir)
    intdir = out.stdout.strip().splitlines()[-1].strip() if out.stdout.strip() else ""
    if not intdir:
        return None
    return os.path.normpath(os.path.join(proj.dir, intdir))


def pch_is_stale(proj, intdir):
    if not proj.pch_source or not intdir:
        return False
    pchs = glob.glob(os.path.join(intdir, "*.pch"))
    if not pchs:
        return True
    built = max(os.path.getmtime(p) for p in pchs)
    inputs = [proj.pch_source]
    if proj.pch_header:
        h = os.path.join(os.path.dirname(proj.pch_source), proj.pch_header)
        if os.path.isfile(h):
            inputs.append(h)
    return any(os.path.getmtime(i) > built for i in inputs)


def includers(proj, header, limit):
    name = os.path.basename(header)
    pat = re.compile(r'^\s*#\s*include\s*[<"](?:[^">]*[/\\])?' + re.escape(name) + r'[">]', re.M | re.I)
    found = []
    for src in proj.sources:
        if src == proj.pch_source:
            continue
        try:
            with open(src, encoding="utf-8", errors="replace") as f:
                if pat.search(f.read()):
                    found.append(src)
        except OSError:
            continue
        if len(found) >= limit:
            break
    return found


def run_compile(msbuild, proj, sln_dir, files):
    # A ; in a command-line /p: splits properties, so the list goes in a response file, quoted.
    selected = ";".join(proj.rel(f) for f in files)
    rsp = os.path.join(tempfile.gettempdir(), f"compile_check_{os.getpid()}.rsp")
    with open(rsp, "w", encoding="utf-8") as f:
        f.write(f'/p:SelectedFiles="{selected}"\n')
    env = dict(os.environ, VSLANG="1033", DOTNET_CLI_UI_LANGUAGE="en")
    # /bigobj only changes the .obj format (never linked here): huge files like madman's DevSys.cpp need it in Debug.
    env["CL"] = ("/bigobj " + env.get("CL", "")).strip()
    try:
        out = subprocess.run(msbuild_cmd(msbuild, proj, sln_dir, ["/t:ClCompile", f"@{rsp}"]),
                             capture_output=True, cwd=proj.dir, env=env)
    finally:
        os.remove(rsp)
    text = (out.stdout + out.stderr).decode("utf-8", errors="replace")
    return out.returncode, text


def show(path):
    try:
        rel = os.path.relpath(path)
        return path if rel.startswith("..") else rel
    except ValueError:
        return path


CODE = re.compile(r"^(?P<code>[A-Z]+\d+):(?P<rest>.*)$")


def repo_root(path):
    d = os.path.dirname(path)
    while not os.path.exists(os.path.join(d, ".git")):
        parent = os.path.dirname(d)
        if parent == d:
            return os.path.dirname(path)
        d = parent
    return d


def parse(text, proj, all_warnings):
    """Errors and warnings, deduplicated, as 'file:line: kind msg'. A multi-line message is joined into one line.
    Warnings from files outside the project's repo (engine headers for a game, SDK, STL) are left out unless
    all_warnings."""
    root = norm(repo_root(proj.path)) + os.sep
    out, errors = [], 0      # out: [key, text, is_error, shown]
    index = {}
    last = None
    for raw in text.splitlines():
        m = DIAG.match(raw)
        if m:
            f = m.group("file").strip()
            if not os.path.isabs(f):
                f = os.path.join(proj.dir, f)
            f = os.path.normpath(f)
            head = f"{show(f)}:{m.group('line')}"
            inside = norm(f).startswith(root)
        else:
            m = OTHER.match(raw)
            if not m:
                continue
            head, inside = m.group("head"), True
        kind, msg = m.group("kind"), m.group("msg")
        c = CODE.match(msg)
        if c and last is not None and (c.group("rest") == "" or c.group("rest").startswith("  "))                 and last[0][0] == head and last[0][1] == c.group("code"):
            if c.group("rest").strip() and not last[3]:
                last[1] += " " + c.group("rest").strip()
            continue
        key = (head, c.group("code") if c else msg)
        line = f"{head}: {kind} {msg}"
        if (head, line) in index:
            last = index[(head, line)]
            last[3] = True   # a repeat: don't append its continuation lines again
            continue
        is_error = "error" in kind
        entry = [key, line, is_error, False]
        if is_error or inside or all_warnings:
            out.append(entry)
        index[(head, line)] = entry
        last = entry
        if is_error:
            errors += 1
    return [e[1] for e in out], errors


def main():
    global verbose
    ap = argparse.ArgumentParser(description="Compile only the given files (no link), Debug|x64.")
    ap.add_argument("files", nargs="+")
    ap.add_argument("--project", help="the .vcxproj (default: the nearest one above each file)")
    ap.add_argument("--all-warnings", action="store_true",
                    help="also warnings from files outside the project's repo (engine headers, SDK, STL)")
    ap.add_argument("-v", "--verbose", action="store_true", help="print what is compiled and the times")
    args = ap.parse_args()
    verbose = args.verbose

    # Group the files by project.
    jobs = {}  # vcxproj -> list of changed files
    for f in args.files:
        f = os.path.abspath(f)
        ext = os.path.splitext(f)[1].lower()
        if ext not in SOURCE_EXT | HEADER_EXT:
            continue
        proj = os.path.abspath(args.project) if args.project else find_vcxproj(f)
        if not proj:
            log(f"skip {show(f)}: no .vcxproj above it")
            continue
        jobs.setdefault(proj, []).append(f)
    if not jobs:
        log("nothing to compile")
        return 0

    msbuild = find_msbuild()
    failed = False
    for proj_path, changed in jobs.items():
        proj = Project(proj_path)
        sln_dir = find_solution_dir(proj_path)
        to_compile, problems = [], []
        for f in changed:
            ext = os.path.splitext(f)[1].lower()
            if ext in SOURCE_EXT:
                if norm(f) in proj.by_norm:
                    to_compile.append(proj.by_norm[norm(f)])
                elif os.path.isfile(f):
                    problems.append(f"{show(f)}: error: not in {os.path.basename(proj_path)}: add it to the project")
                continue
            if not os.path.isfile(f):
                continue  # a deleted header: nothing to compile
            stem = os.path.splitext(os.path.basename(f))[0].lower()
            same = [s for s in proj.sources
                    if os.path.splitext(os.path.basename(s))[0].lower() == stem and s != proj.pch_source]
            same.sort(key=lambda s: s != os.path.splitext(f)[0] + os.path.splitext(s)[1])
            to_compile += same[:1]
            to_compile += [s for s in includers(proj, f, MAX_INCLUDERS + len(same[:1])) if s not in same[:1]][:MAX_INCLUDERS]
        to_compile = list(dict.fromkeys(s for s in to_compile if s != proj.pch_source))
        for p in problems:
            print(p)
            failed = True

        compiled_pch = proj.pch_source and any(norm(f) == norm(proj.pch_source) for f in changed)
        if proj.pch_source and not compiled_pch:
            intdir = get_intdir(msbuild, proj, sln_dir)
            if pch_is_stale(proj, intdir):
                compiled_pch = True
        if compiled_pch:
            t = time.time()
            log(f"[{os.path.basename(proj_path)}] precompiled header: {proj.rel(proj.pch_source)}")
            code, text = run_compile(msbuild, proj, sln_dir, [proj.pch_source])
            lines, errors = parse(text, proj, args.all_warnings)
            for line in lines:
                print(line)
            log(f"  {time.time() - t:.1f}s")
            if code != 0 or errors:
                if not lines:
                    print(text.strip()[-2000:])
                print(f"compile_check: the precompiled header failed; nothing else compiled")
                failed = True
                continue

        if not to_compile:
            continue
        t = time.time()
        log(f"[{os.path.basename(proj_path)}] " + ", ".join(proj.rel(s) for s in to_compile))
        code, text = run_compile(msbuild, proj, sln_dir, to_compile)
        lines, errors = parse(text, proj, args.all_warnings)
        for line in lines:
            print(line)
        log(f"  {time.time() - t:.1f}s")
        if errors or code != 0:
            if code != 0 and not errors:
                print(text.strip()[-2000:])
            failed = True

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
