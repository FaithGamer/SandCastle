#!/usr/bin/env python3
"""archlint: checks the SandCastle game rules a script can check.

Modes (see README.md):
  --hook             PostToolUse hook (Edit|Write): reads the hook JSON on stdin, checks that one file.
  --changed          Stop hook: reads the hook JSON on stdin, checks the files git sees as changed or new,
                     the .vcxproj listing and the shared rule copies, and runs the game's own check scripts.
  --init-baseline    writes archlint_baseline.json from the whole project.
  --update-baseline  rewrites archlint_baseline.json, only ever lowering its numbers.
  <files...>         checks the given files (manual run).

Problems: one line each on stderr, exit 2. Nothing found: no output, exit 0.
Standard library only.
"""

import fnmatch
import json
import os
import re
import subprocess
import sys

CONFIG_NAME = "archlint.json"
BASELINE_NAME = "archlint_baseline.json"

DEFAULT_CONFIG = {
    "src_dirs": ["src"],
    "shader_dirs": ["assets/shaders"],
    "limits": {".cpp": 1500, ".h": 400},
    "baseline_margin": {"lines": 50, "percent": 2},
    "ui_files": ["*Ui.cpp", "InitUI.cpp", "DevSys*"],
    "member_types_allowed": ["Signal"],
    "assets_get_types_allowed": ["Textual"],
    "numbered_allow": ["Vec[234]*", "Mat[234]*", "Int128*", "Utf8*", "Utf16*", "Utf32*", "Md5*", "Sha1*",
                       "Sha256*", "Base64*", "Float16*", "Crc32*"],
    "ignore": [],
    "exempt": {"assets-get": ["Init*.cpp"]},
    # Opt-in: the SetScope rule came after madman's systems, and madman keeps its manual pattern (it never changes
    # for this rule). New games (the scaffold) and girlfriend turn it on in their archlint.json.
    "data_scope": False,
    "rules_master": None,
    "rules_copy_dir": ".claude/rules/sandcastle",
    # The game's own check scripts (see README, "A game's own checks"): run in --changed and manual mode.
    "checks": [],
}

GAME_CHECK_TIMEOUT = 60        # seconds, per run of a game's check script (overridable per entry)
GAME_CHECK_MAX_CMDLINE = 24000  # characters of file arguments per run (Windows caps a command line at 32767)

CPP_EXTS = {".cpp", ".h", ".hpp", ".inl", ".cc", ".cxx"}
SHADER_EXTS = {".vert", ".frag", ".geom", ".glsl", ".comp", ".tesc", ".tese"}

# Which rule file (rules/, copied into each game's .claude/rules/sandcastle/) says so.
RULE_FILE = {
    "gamesys-member": "systems.md",
    "assets-get": "systems.md",
    "ui-call": "ui.md",
    "update-name": "systems.md",
    "data-scope": "systems.md",
    "glsl-reserved": "shaders.md",
    "numbered-name": "files.md",
    "size": "files.md",
    "vcxproj": "files.md",
    "rules-copy": "sandcastle.md",
}

# Checks whose existing violations the baseline counts per file.
COUNTED_CHECKS = ["gamesys-member", "assets-get", "ui-call", "update-name", "data-scope", "glsl-reserved"]

# GLSL 3.30 "reserved for future use" words, plus words later versions made keywords.
# NVIDIA accepts most of them as names; Mesa (Steam Deck) refuses the shader.
GLSL_RESERVED = set("""
common partition active asm class union enum typedef template this packed goto inline noinline volatile public
static extern external interface long short double half fixed unsigned superp input output hvec2 hvec3 hvec4
dvec2 dvec3 dvec4 fvec2 fvec3 fvec4 sampler3DRect filter image1D image2D image3D imageCube iimage1D iimage2D
iimage3D iimageCube uimage1D uimage2D uimage3D uimageCube image1DArray image2DArray iimage1DArray iimage2DArray
uimage1DArray uimage2DArray image1DShadow image2DShadow image1DArrayShadow image2DArrayShadow imageBuffer
iimageBuffer uimageBuffer sizeof cast namespace using row_major
sample patch subroutine buffer shared coherent restrict readonly writeonly precise resource
""".split())

# The GLSL version that made a reserved word a keyword (a qualifier or a type, not a name). In a shader whose
# #version is at least that, the word is the language, not a name, and isn't flagged.
GLSL_KEYWORD_SINCE = {}
for _w in "double dvec2 dvec3 dvec4 patch sample subroutine precise".split():
    GLSL_KEYWORD_SINCE[_w] = 400
for _w in ("coherent volatile restrict readonly writeonly image1D image2D image3D imageCube iimage1D iimage2D "
           "iimage3D iimageCube uimage1D uimage2D uimage3D uimageCube image1DArray image2DArray iimage1DArray "
           "iimage2DArray uimage1DArray uimage2DArray imageBuffer iimageBuffer uimageBuffer").split():
    GLSL_KEYWORD_SINCE[_w] = 420
for _w in "buffer shared".split():
    GLSL_KEYWORD_SINCE[_w] = 430
GLSL_VERSION_RE = re.compile(r"^[ 	]*#[ 	]*version[ 	]+(\d+)", re.M)


class Problem:
    def __init__(self, path, line, check, msg):
        self.path = path      # root-relative, forward slashes
        self.line = line
        self.check = check
        self.msg = msg

    def text(self):
        return "%s:%d: %s (%s)" % (self.path, self.line, self.msg, RULE_FILE[self.check])


# ---------------------------------------------------------------------------------------------------------------
# Project, config, baseline

def find_root(start):
    """Nearest folder at or above `start` holding archlint.json, else None: a project without one isn't
    checked (so the engine's own sources, or any other folder, never get the game rules)."""
    d = os.path.abspath(start)
    if os.path.isfile(d):
        d = os.path.dirname(d)
    while True:
        if os.path.isfile(os.path.join(d, CONFIG_NAME)):
            return d
        parent = os.path.dirname(d)
        if parent == d:
            return None
        d = parent


def load_config(root):
    cfg = json.loads(json.dumps(DEFAULT_CONFIG))
    path = os.path.join(root, CONFIG_NAME)
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as f:
            user = json.load(f)
        for k, v in user.items():
            if isinstance(v, dict) and isinstance(cfg.get(k), dict):
                cfg[k].update(v)
            else:
                cfg[k] = v
    return cfg


def load_baseline(root):
    path = os.path.join(root, BASELINE_NAME)
    if not os.path.isfile(path):
        return {}
    with open(path, encoding="utf-8") as f:
        data = json.load(f)
    return data.get("files", {})


def write_baseline(root, files):
    path = os.path.join(root, BASELINE_NAME)
    data = {
        "about": "archlint baseline: old files allowed over the size limit (lines) and existing rule breaks "
                 "(counts per check). --update-baseline only lowers these numbers.",
        "files": {k: files[k] for k in sorted(files)},
    }
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


def rel(root, path):
    return os.path.relpath(os.path.abspath(path), root).replace("\\", "/")


def glob_match(relpath, patterns):
    base = relpath.rsplit("/", 1)[-1]
    for p in patterns:
        if fnmatch.fnmatch(relpath, p) or ("/" not in p and fnmatch.fnmatch(base, p)):
            return True
    return False


def under(relpath, dirs):
    return any(relpath == d.rstrip("/") or relpath.startswith(d.rstrip("/") + "/") for d in dirs)


def file_kind(relpath, cfg):
    """'cpp', 'shader' or None (not checked)."""
    if relpath.startswith("../") or glob_match(relpath, cfg["ignore"]):
        return None
    ext = os.path.splitext(relpath)[1].lower()
    if ext in CPP_EXTS and under(relpath, cfg["src_dirs"]):
        return "cpp"
    if ext in SHADER_EXTS and under(relpath, cfg["shader_dirs"]):
        return "shader"
    return None


# ---------------------------------------------------------------------------------------------------------------
# C++ text preparation

def strip_code(text, keep_preproc=True):
    """Blank comments and the insides of string/char literals (newlines kept, so offsets and lines hold).
    With keep_preproc False, preprocessor lines are blanked too."""
    out = list(text)
    n = len(text)
    i = 0
    line_start = True
    while i < n:
        c = text[i]
        if c == "\n":
            line_start = True
            i += 1
            continue
        if line_start and c in " \t":
            i += 1
            continue
        if line_start and c == "#" and not keep_preproc:
            # blank to end of line, following backslash continuations
            while i < n:
                if text[i] == "\n":
                    if i > 0 and text[i - 1] == "\\":
                        i += 1
                        continue
                    break
                out[i] = " "
                i += 1
            continue
        line_start = False
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            while i < n and text[i] != "\n":
                out[i] = " "
                i += 1
            continue
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            for k in range(i, j):
                if out[k] != "\n":
                    out[k] = " "
            i = j
            continue
        if c == "R" and i + 1 < n and text[i + 1] == '"' and (i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_")):
            m = re.match(r'R"([^(\s]{0,16})\(', text[i:])
            if m:
                end = text.find(")" + m.group(1) + '"', i + m.end())
                end = n if end < 0 else end
                for k in range(i + m.end(), end):
                    if out[k] != "\n":
                        out[k] = " "
                i = end + len(m.group(1)) + 2
                continue
        if c == '"' or (c == "'" and not (i > 0 and text[i - 1].isalnum())):
            q = c
            j = i + 1
            while j < n and text[j] != q and text[j] != "\n":
                if text[j] == "\\":
                    out[j] = " "
                    j += 1
                    if j < n and text[j] != "\n":
                        out[j] = " "
                    j += 1
                    continue
                out[j] = " "
                j += 1
            i = j + 1
            continue
        i += 1
    return "".join(out)


class LineIndex:
    def __init__(self, text):
        self.starts = [0]
        for m in re.finditer("\n", text):
            self.starts.append(m.end())

    def line(self, offset):
        lo, hi = 0, len(self.starts) - 1
        while lo < hi:
            mid = (lo + hi + 1) // 2
            if self.starts[mid] <= offset:
                lo = mid
            else:
                hi = mid - 1
        return lo + 1


def drop_angles(s):
    """Remove template argument lists (best effort: '<' that follows an identifier)."""
    out = []
    depth = 0
    last = ""  # last non-space character kept
    for c in s:
        if c == "<" and (depth > 0 or last.isalnum() or last == "_"):
            depth += 1
            continue
        if c == ">" and depth > 0:
            depth -= 1
            continue
        if depth == 0:
            out.append(c)
            if not c.isspace():
                last = c
    return "".join(out)


ACCESS_RE = re.compile(r"\b(?:public|protected|private)\s*:(?!:)")
TEMPLATE_PREFIX_RE = re.compile(r"^\s*template\s*")
IDENT_RE = re.compile(r"[A-Za-z_]\w*")


def strip_template_prefix(h):
    m = TEMPLATE_PREFIX_RE.match(h)
    if not m:
        return h
    i = m.end()
    if i < len(h) and h[i] == "<":
        depth = 0
        while i < len(h):
            if h[i] == "<":
                depth += 1
            elif h[i] == ">":
                depth -= 1
                if depth == 0:
                    return h[i + 1:]
            i += 1
    return h


def top_level_eq(s):
    """Index of the first plain '=' (not ==, <=, >=, !=, operator=), or -1."""
    s2 = re.sub(r"operator\s*[^\s(]*", lambda m: " " * len(m.group(0)), s)
    for m in re.finditer(r"=", s2):
        i = m.start()
        before = s2[i - 1] if i > 0 else ""
        after = s2[i + 1] if i + 1 < len(s2) else ""
        if before in "=<>!+-*/%&|^" or after == "=":
            continue
        return i
    return -1


def classify(head, parent_kind):
    """Kind of the block a '{' opens, from the text before it: namespace, type, function, init or other."""
    h = ACCESS_RE.sub(" ", head)
    h = strip_template_prefix(h).strip()
    h = re.sub(r"^\[\[.*?\]\]\s*", "", h)
    if not h:
        return "other", ""
    if re.match(r"(inline\s+)?namespace\b", h) or re.match(r'extern\s*"', h):
        return "namespace", ""
    eq = top_level_eq(h)
    paren = h.find("(")
    if re.match(r"(typedef\s+)?(class|struct|union|enum)\b", h) and (paren < 0 or (0 <= eq < paren)):
        if 0 <= eq:
            return "init", ""
        decl = re.split(r"(?<!:):(?!:)", h, 1)[0]
        decl = re.sub(r"\bfinal\b", " ", decl)
        decl = re.sub(r"alignas\s*\([^)]*\)", " ", decl)
        ids = IDENT_RE.findall(decl)
        return "type", (ids[-1] if ids else "")
    if parent_kind in ("function", "other", "init"):
        return "other", ""
    if h.count("(") > h.count(")"):
        return "init", ""   # a braced default argument or initializer inside a parameter list
    if eq >= 0 and (paren < 0 or eq < paren):
        return "init", ""
    if paren >= 0:
        pre = drop_angles(h[:paren])
        ids = IDENT_RE.findall(pre)
        return "function", (ids[-1] if ids else "")
    return "init", ""


def scan_blocks(code):
    """Walk the braces of preprocessor-free code.
    Returns (blocks, members): blocks = [(start, end, kind, name, depth_parent_index)],
    members = [(type_block_index, stmt_start, stmt_text)] for ';'-ended statements directly in a type body."""
    blocks = []
    stack = []        # indices into blocks
    saved = []        # stmt_start saved at each push
    members = []
    stmt_start = 0
    for i, c in enumerate(code):
        if c == "{":
            parent = blocks[stack[-1]] if stack else None
            kind, name = classify(code[stmt_start:i], parent[2] if parent else None)
            blocks.append([i, len(code), kind, name, stack[-1] if stack else -1])
            stack.append(len(blocks) - 1)
            saved.append(stmt_start)
            stmt_start = i + 1
        elif c == "}":
            if not stack:
                stmt_start = i + 1
                continue
            idx = stack.pop()
            prev_start = saved.pop()
            blocks[idx][1] = i
            stmt_start = prev_start if blocks[idx][2] == "init" else i + 1
        elif c == ";":
            if stack and blocks[stack[-1]][2] == "init":
                continue
            if stack and blocks[stack[-1]][2] == "type":
                members.append((stack[-1], stmt_start, code[stmt_start:i]))
            stmt_start = i + 1
    return blocks, members


def enclosing_function(blocks, offset):
    """Name of the outermost function block holding `offset`, or None."""
    best = None
    for b in blocks:
        if b[2] == "function" and b[0] < offset < b[1]:
            if best is None or b[0] < best[0]:
                best = b
    return best[3] if best else None


def member_name(stmt, allowed_types=()):
    """The data member a class-body statement declares, or None (method, type, alias, constant...)."""
    s = ACCESS_RE.sub(" ", stmt)
    s = re.sub(r"\[\[.*?\]\]", " ", s).strip()
    if not s:
        return None
    if re.match(r"(using|typedef|friend|static_assert|template|enum|struct|class|union|namespace|public|"
                r"private|protected)\b", s):
        return None
    eq = top_level_eq(s)
    if eq >= 0:
        s = s[:eq]
    s = s.split("{", 1)[0]
    for t in allowed_types:
        if re.match(r"(?:mutable\s+|inline\s+)*(?:\w+\s*::\s*)*%s\s*<" % re.escape(t), s.strip()):
            return None
    s = drop_angles(s)
    if "(" in s or "operator" in s:
        return None
    if re.search(r"\b(constexpr|consteval)\b", s):
        return None
    if re.search(r"\bstatic\b", s) and re.search(r"\bconst\b", s):
        return None
    s = re.sub(r"\[[^\]]*\]", " ", s)        # array sizes
    s = re.split(r"(?<!:):(?!:)", s, 1)[0]    # bit-field width
    ids = IDENT_RE.findall(s)
    if len(ids) < 2:
        return None
    return ids[-1]


# ---------------------------------------------------------------------------------------------------------------
# The file checks

GAMESYS_RE = re.compile(r"\b(?:class|struct)\s+(\w+)[^;{(]*?:[^;{]*\bGameSys\s*<")
ASSETS_GET_RE = re.compile(r"(?<![\w])Assets\s*::\s*Get\b")
UI_RE = re.compile(r"(?<![\w])Ui\s*::\s*\w")
PUSH_RE = re.compile(r"\bPush(Enter|Exit|Update|FixedUpdate|LateUpdate)\s*\(\s*[^;]*?,\s*&\s*(?:[\w:]*::)?"
                     r"(Update|FixedUpdate|LateUpdate)\s*\)")
LOAD_NAME_RE = re.compile(r"^Load(?:[A-Z0-9_]|$)")
PUSH_HANDLER_RE = re.compile(r"\bPush(Enter|Exit|Update|FixedUpdate|LateUpdate)\s*\(\s*[^;]*?,\s*&\s*(?:[\w:]*::)?"
                             r"(\w+)\s*\)")
DATA_CALL_RE = re.compile(r"(?<![\w.>:])(?:this\s*->\s*)?(CreateData|DeleteData)\s*\(")
SET_SCOPE_RE = re.compile(r"(?<![\w.>:])SetScope\s*\(")


def check_cpp(relpath, text, cfg):
    problems = []
    code = strip_code(text)
    lines = LineIndex(code)
    structure = strip_code(text, keep_preproc=False)
    blocks, members = scan_blocks(structure)

    # GameSys subclass member data
    gamesys_types = set()
    for m in GAMESYS_RE.finditer(structure):
        brace = structure.find("{", m.end())
        for idx, b in enumerate(blocks):
            if b[0] == brace and b[2] == "type":
                gamesys_types.add(idx)
    for idx, start, stmt in members:
        if idx not in gamesys_types:
            continue
        name = member_name(stmt, cfg["member_types_allowed"])
        if name:
            off = start + re.match(r"(?:\s|\b(?:public|protected|private)\s*:(?!:))*", stmt).end()
            problems.append(Problem(relpath, lines.line(off), "gamesys-member",
                                    "member data `%s` in GameSys subclass %s: put it on the system's Data "
                                    "(or Asset) component" % (name, blocks[idx][3])))

    # Assets::Get outside LoadAssets / Load*
    for m in ASSETS_GET_RE.finditer(structure):
        t = re.match(r"\s*<\s*(?:\w+\s*::\s*)*(\w+)", structure[m.end():m.end() + 80])
        if t and t.group(1) in cfg["assets_get_types_allowed"]:
            continue   # localized text: looked up when shown, since the language can change
        fn = enclosing_function(blocks, m.start())
        if fn and LOAD_NAME_RE.match(fn):
            continue
        where = ("in %s()" % fn) if fn else "outside any function"
        problems.append(Problem(relpath, lines.line(m.start()), "assets-get",
                                "Assets::Get %s: only LoadAssets or a Load* function fetches assets "
                                "(keep the pointer on the Asset component)" % where))

    # Ui:: outside UI files
    if not glob_match(relpath, cfg["ui_files"]):
        seen = set()
        for m in UI_RE.finditer(code):
            ln = lines.line(m.start())
            if ln in seen:
                continue
            seen.add(ln)
            problems.append(Problem(relpath, ln, "ui-call",
                                    "Ui:: call outside a UI file: move it to the system's XSysUi.cpp"))

    # State-bound method named Update / FixedUpdate / LateUpdate
    for m in PUSH_RE.finditer(code):
        problems.append(Problem(relpath, lines.line(m.start()), "update-name",
                                "state-bound method named %s passed to Push%s: it overrides System::%s; "
                                "name it On<State>%s" % (m.group(2), m.group(1), m.group(2), m.group(2))))

    # CreateData / DeleteData in a state callback (or next to SetScope): state-bound Data uses SetScope
    if not cfg.get("data_scope"):
        return problems
    handlers = {}
    for m in PUSH_HANDLER_RE.finditer(code):
        handlers.setdefault(m.group(2), "Push" + m.group(1))
    scoped = SET_SCOPE_RE.search(code) is not None
    for m in DATA_CALL_RE.finditer(structure):
        fn = enclosing_function(blocks, m.start())
        call = m.group(1)
        if scoped:
            msg = ("%s() in a system that calls SetScope: the engine owns its Data's lifetime, drop the manual "
                   "call" % call)
        elif fn in handlers:
            msg = ("%s() in %s(), a %s state callback: Data that lives with a state uses SetScope(state) in "
                   "LinkCallbacks (manual CreateData/DeleteData only for app-wide Data, with a comment why)"
                   % (call, fn, handlers[fn]))
        else:
            continue
        problems.append(Problem(relpath, lines.line(m.start()), "data-scope", msg))
    return problems


def check_shader(relpath, text):
    problems = []
    code = strip_code(text)
    lines = LineIndex(code)
    vm = GLSL_VERSION_RE.search(code)
    version = int(vm.group(1)) if vm else 110
    for m in IDENT_RE.finditer(code):
        word = m.group(0)
        if word in GLSL_RESERVED and version < GLSL_KEYWORD_SINCE.get(word, 10**9):
            problems.append(Problem(relpath, lines.line(m.start()), "glsl-reserved",
                                    "`%s` is a GLSL reserved word: rename it (Mesa, on the Steam Deck, refuses "
                                    "the shader)" % m.group(0)))
    return problems


NUMBERED_RE = re.compile(r"[A-Za-z_]\d+$")


def check_name(relpath, cfg):
    stem = os.path.splitext(relpath.rsplit("/", 1)[-1])[0]
    if NUMBERED_RE.search(stem) and not any(fnmatch.fnmatch(stem, p) for p in cfg["numbered_allow"]):
        return [Problem(relpath, 1, "numbered-name",
                        "numbered file name `%s`: split by topic (XSysDraft.cpp), never by number" % stem)]
    return []


def size_limit(relpath, cfg):
    return cfg["limits"].get(os.path.splitext(relpath)[1].lower())


def allowed_growth(base_lines, cfg):
    m = cfg["baseline_margin"]
    return base_lines + max(int(m.get("lines", 0)), int(base_lines * float(m.get("percent", 0)) / 100))


def count_lines(text):
    if not text:
        return 0
    return text.count("\n") + (0 if text.endswith("\n") else 1)


def raw_problems(root, relpath, cfg):
    """Every problem in one file, before the baseline and exemptions."""
    kind = file_kind(relpath, cfg)
    if kind is None:
        return []
    path = os.path.join(root, relpath)
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            text = f.read()
    except OSError:
        return []
    if kind == "shader":
        problems = check_shader(relpath, text)
    else:
        problems = check_cpp(relpath, text, cfg) + check_name(relpath, cfg)
        limit = size_limit(relpath, cfg)
        n = count_lines(text)
        if limit and n > limit:
            problems.append(Problem(relpath, n, "size", "%d lines, over the %d limit" % (n, limit)))
    return [p for p in problems if not glob_match(relpath, cfg["exempt"].get(p.check, []))]


def added_lines(root, relpath):
    """Lines added or changed against HEAD (all lines if git doesn't know the file), or None if git can't say."""
    try:
        tracked = subprocess.run(["git", "-C", root, "ls-files", "--error-unmatch", "--", relpath],
                                 capture_output=True, text=True, timeout=5)
        if tracked.returncode != 0:
            return None if "not a git repository" in tracked.stderr else "all"
        diff = subprocess.run(["git", "-C", root, "diff", "-U0", "HEAD", "--", relpath],
                              capture_output=True, text=True, timeout=5, encoding="utf-8", errors="replace")
    except (OSError, subprocess.SubprocessError):
        return None
    if diff.returncode != 0:
        return None
    out = set()
    for m in re.finditer(r"^@@ -\S+ \+(\d+)(?:,(\d+))? @@", diff.stdout, re.M):
        start, count = int(m.group(1)), int(m.group(2) if m.group(2) is not None else 1)
        out.update(range(start, start + count))
    return out


def file_problems(root, relpath, cfg, baseline):
    """The problems to report for one file: baseline counts and sizes applied."""
    problems = raw_problems(root, relpath, cfg)
    base = baseline.get(relpath, {})
    out = []
    for check in COUNTED_CHECKS:
        found = [p for p in problems if p.check == check]
        allowed = int(base.get(check, 0))
        if len(found) <= allowed:
            continue
        if allowed == 0:
            out.extend(found)
            continue
        new = added_lines(root, relpath)
        picked = found if new in (None, "all") else [p for p in found if p.line in new]
        if not picked:
            picked = found[:1]
        for p in picked:
            p.msg += " [baseline allows %d in this file, now %d]" % (allowed, len(found))
        out.extend(picked)
    for p in problems:
        if p.check == "size":
            n = p.line
            if "lines" in base:
                cap = allowed_growth(int(base["lines"]), cfg)
                if n <= cap:
                    continue
                p.msg = "%d lines: an old big file may grow only to %d (baseline %d); split new code into a " \
                        "topic file of the same class" % (n, cap, int(base["lines"]))
            else:
                p.msg += ": split by topic into a file of the same class (XSysDraft.cpp)"
            out.append(p)
        elif p.check == "numbered-name":
            out.append(p)
    out.sort(key=lambda p: p.line)
    return out


# ---------------------------------------------------------------------------------------------------------------
# Project mode

def git_changed(root):
    """Root-relative paths git sees as changed, staged or new (deleted ones left out)."""
    try:
        top = subprocess.run(["git", "-C", root, "rev-parse", "--show-toplevel"],
                             capture_output=True, text=True, timeout=10)
        if top.returncode != 0:
            return []
        st = subprocess.run(["git", "-C", root, "status", "--porcelain=v1", "-z", "-uall", "--", "."],
                            capture_output=True, timeout=20)
    except (OSError, subprocess.SubprocessError):
        return []
    toplevel = top.stdout.strip()
    entries = st.stdout.decode("utf-8", "replace").split("\0")
    out = []
    i = 0
    while i < len(entries):
        e = entries[i]
        i += 1
        if len(e) < 4:
            continue
        code, path = e[:2], e[3:]
        if code[0] in "RC":
            i += 1  # the old name follows
        if "D" in code:
            continue
        full = os.path.join(toplevel, path)
        if os.path.isfile(full):
            out.append(rel(root, full))
    return out


def check_vcxproj(root, changed, cfg):
    projs = [n for n in os.listdir(root) if n.endswith(".vcxproj")]
    if not projs:
        return []
    listed = set()
    for n in projs:
        with open(os.path.join(root, n), encoding="utf-8", errors="replace") as f:
            for m in re.finditer(r'Include="([^"]+)"', f.read()):
                listed.add(m.group(1).replace("\\", "/").lower().lstrip("./"))
    problems = []
    for relpath in changed:
        if file_kind(relpath, cfg) != "cpp":
            continue
        if relpath.lower() not in listed and not glob_match(relpath, cfg["exempt"].get("vcxproj", [])):
            problems.append(Problem(relpath, 1, "vcxproj", "not listed in %s: add it (ClCompile / ClInclude)"
                                    % " / ".join(projs)))
    return problems


def is_copy_of(copy_text, master_text):
    """A copy matches its master exactly, or with one added line (the 'this is a copy' note)."""
    a = master_text.replace("\r\n", "\n").split("\n")
    b = copy_text.replace("\r\n", "\n").split("\n")
    if a == b:
        return True
    if len(b) != len(a) + 1:
        return False
    for i in range(len(b)):
        if b[:i] + b[i + 1:] == a:
            return True
    return False


def check_rules_copies(root, cfg):
    """Warnings (never blocking) when .claude/rules/sandcastle/ drifted from the master rules."""
    master = cfg.get("rules_master")
    if master:
        master = master if os.path.isabs(master) else os.path.join(root, master)
    else:
        master = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "rules"))
    copies = os.path.join(root, cfg["rules_copy_dir"])
    if not os.path.isdir(master) or not os.path.isdir(copies):
        return []
    warn = []
    masters = {n for n in os.listdir(master) if n.endswith(".md")}
    have = {n for n in os.listdir(copies) if n.endswith(".md")}
    copy_rel = cfg["rules_copy_dir"].rstrip("/")
    for n in sorted(masters):
        if n not in have:
            warn.append("%s/%s: missing" % (copy_rel, n))
            continue
        with open(os.path.join(master, n), encoding="utf-8", errors="replace") as f:
            mt = f.read()
        with open(os.path.join(copies, n), encoding="utf-8", errors="replace") as f:
            ct = f.read()
        if not is_copy_of(ct, mt):
            warn.append("%s/%s: differs from the master" % (copy_rel, n))
    for n in sorted(have - masters):
        warn.append("%s/%s: its master is gone" % (copy_rel, n))
    if warn:
        warn = ["warning: the shared rule copies are out of date; run sync_rules.py on this project "
                "(not your task's fault, carry on): " + "; ".join(warn) + " (sandcastle.md)"]
    return warn


# ---------------------------------------------------------------------------------------------------------------
# A game's own checks

def game_check_entries(cfg):
    """[(script, args, timeout)] from archlint.json's "checks", plus warnings for entries archlint can't read."""
    raw = cfg.get("checks") or []
    if not isinstance(raw, list):
        return [], ["warning: %s \"checks\" must be a list; no game check ran" % CONFIG_NAME]
    out, warn = [], []
    for e in raw:
        if isinstance(e, str):
            e = {"script": e}
        if not isinstance(e, dict) or not isinstance(e.get("script"), str) or not e["script"]:
            warn.append("warning: %s \"checks\" entry %s isn't a script path or {\"script\": ...}; skipped"
                        % (CONFIG_NAME, json.dumps(e)))
            continue
        args = e.get("args") or []
        if not isinstance(args, list):
            args = [args]
        try:
            timeout = float(e.get("timeout") or GAME_CHECK_TIMEOUT)
        except (TypeError, ValueError):
            timeout = GAME_CHECK_TIMEOUT
        out.append((e["script"], [str(a) for a in args], timeout))
    return out, warn


def chunk_files(files):
    """Split the file list so no run's command line passes GAME_CHECK_MAX_CMDLINE characters."""
    chunks, cur, size = [], [], 0
    for f in files:
        if cur and size + len(f) + 3 > GAME_CHECK_MAX_CMDLINE:
            chunks.append(cur)
            cur, size = [], 0
        cur.append(f)
        size += len(f) + 3
    if cur:
        chunks.append(cur)
    return chunks


def game_check_failed(script, why):
    return ("warning: the game check %s could not run (%s), so what it checks wasn't checked; fix it or its "
            "path in %s (not your task's fault, carry on)" % (script, why, CONFIG_NAME))


def run_game_check(root, script, args, timeout, files):
    """Runs one game check script on `files` (root-relative). Returns (problem lines, warnings).
    Exit 0: fine (output ignored). Exit 2: each non-empty output line is a problem. Anything else (missing script,
    crash, timeout, other exit code): one non-blocking warning, never a problem."""
    path = script if os.path.isabs(script) else os.path.join(root, script)
    if not os.path.isfile(path):
        return [], [game_check_failed(script, "not found")]
    cmd = [sys.executable, path] if path.lower().endswith((".py", ".pyw")) else [path]
    env = dict(os.environ, PYTHONIOENCODING="utf-8", ARCHLINT_ROOT=root)
    lines = []
    for chunk in chunk_files(files):
        try:
            res = subprocess.run(cmd + args + ["--changed"] + chunk, cwd=root, env=env, capture_output=True,
                                 timeout=timeout, stdin=subprocess.DEVNULL)
        except subprocess.TimeoutExpired:
            return [], [game_check_failed(script, "timed out after %gs" % timeout)]
        except OSError as e:
            return [], [game_check_failed(script, "couldn't start: %s" % (e.strerror or e))]
        out = (res.stdout or b"").decode("utf-8", "replace") + "\n" + (res.stderr or b"").decode("utf-8", "replace")
        out_lines = [l.rstrip() for l in out.replace("\r\n", "\n").split("\n") if l.strip()]
        if res.returncode == 0:
            continue
        if res.returncode == 2:
            lines += out_lines or ["%s: reported problems but printed none" % script]
            continue
        last = out_lines[-1] if out_lines else "no output"
        return [], [game_check_failed(script, "exit %d: %s" % (res.returncode, last[:200]))]
    return lines, []


def run_game_checks(root, cfg, files):
    """Every script in archlint.json's "checks", on the given root-relative files (none: nothing runs)."""
    entries, warn = game_check_entries(cfg)
    files = [f for f in files if not glob_match(f, cfg["ignore"])]
    lines = []
    if not files:
        return lines, warn
    for script, args, timeout in entries:
        l, w = run_game_check(root, script, args, timeout, files)
        lines += l
        warn += w
    return lines, warn


# ---------------------------------------------------------------------------------------------------------------
# Baseline writing

def all_files(root, cfg):
    out = []
    for d in cfg["src_dirs"] + cfg["shader_dirs"]:
        base = os.path.join(root, d)
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames[:] = [x for x in dirnames if not x.startswith(".")]
            for n in filenames:
                r = rel(root, os.path.join(dirpath, n))
                if file_kind(r, cfg):
                    out.append(r)
    return sorted(out)


def measure(root, cfg):
    """{relpath: {"lines": n (only when over the limit), check: count}} for every file with something to note."""
    files = {}
    for r in all_files(root, cfg):
        entry = {}
        for p in raw_problems(root, r, cfg):
            if p.check == "size":
                entry["lines"] = p.line
            elif p.check in COUNTED_CHECKS:
                entry[p.check] = entry.get(p.check, 0) + 1
        if entry:
            files[r] = entry
    return files


def init_baseline(root, cfg):
    files = measure(root, cfg)
    write_baseline(root, files)
    names = [p for p in all_files(root, cfg) for _ in check_name(p, cfg)]
    print("archlint: wrote %s (%d files)" % (BASELINE_NAME, len(files)))
    if names:
        print("archlint: numbered file names are never baselined; rename them or exempt them in %s:\n  %s"
              % (CONFIG_NAME, "\n  ".join(names)))


def update_baseline(root, cfg):
    old = load_baseline(root)
    now = measure(root, cfg)
    new = {}
    lowered = 0
    for r, entry in old.items():
        cur = now.get(r, {})
        kept = {}
        for k, v in entry.items():
            c = cur.get(k, 0)
            if c > 0:
                kept[k] = min(int(v), c)
            if kept.get(k, 0) != int(v):
                lowered += 1
        if kept:
            new[r] = kept
    write_baseline(root, new)
    print("archlint: %s updated, %d number(s) lowered or dropped" % (BASELINE_NAME, lowered))


# ---------------------------------------------------------------------------------------------------------------
# Entry points

def read_stdin_json():
    try:
        data = sys.stdin.read()
        return json.loads(data) if data.strip() else {}
    except (ValueError, OSError):
        return {}


def report(problems, warnings=(), game_lines=()):
    """Problems (and a game check's problem lines) block: stderr, exit 2. Warnings alone don't."""
    if problems or game_lines:
        lines = [p.text() for p in problems] + list(game_lines) + list(warnings)
        sys.stderr.write("archlint:\n" + "\n".join(lines) + "\n")
        return 2
    if warnings:
        # Not blocking: shown to the user, the turn goes on.
        sys.stdout.write(json.dumps({"systemMessage": "archlint " + "\n".join(warnings)}) + "\n")
    return 0


def run_files(paths, root=None, game_checks=True):
    problems = []
    by_root = {}
    for path in paths:
        r = root or find_root(path)
        if not r:
            continue
        cfg = load_config(r)
        problems += file_problems(r, rel(r, path), cfg, load_baseline(r))
        by_root.setdefault(r, (cfg, []))[1].append(rel(r, path))
    if not game_checks:
        return report(problems)
    game_lines, warnings = [], []
    for r, (cfg, rels) in by_root.items():
        l, w = run_game_checks(r, cfg, rels)
        game_lines += l
        warnings += w
    return report(problems, warnings, game_lines)


def run_hook(data):
    ti = data.get("tool_input") or {}
    path = ti.get("file_path") or ti.get("notebook_path") or (data.get("tool_response") or {}).get("filePath")
    if not path:
        return 0
    if not os.path.isabs(path):
        path = os.path.join(data.get("cwd") or os.getcwd(), path)
    if not os.path.isfile(path):
        return 0
    return run_files([path], game_checks=False)  # per edit: built-in checks only (scripts run at Stop)


def run_changed(data, root=None):
    if data.get("stop_hook_active"):
        return 0
    root = root or find_root(data.get("cwd") or os.getcwd())
    if not root:
        return 0
    cfg = load_config(root)
    baseline = load_baseline(root)
    changed = git_changed(root)
    problems = []
    for r in changed:
        problems += file_problems(root, r, cfg, baseline)
    problems += check_vcxproj(root, changed, cfg)
    game_lines, game_warn = run_game_checks(root, cfg, changed)
    return report(problems, check_rules_copies(root, cfg) + game_warn, game_lines)


def main(argv):
    args = list(argv)
    root = None
    if "--root" in args:
        i = args.index("--root")
        root = os.path.abspath(args[i + 1])
        del args[i:i + 2]
    try:
        if "--hook" in args:
            return run_hook(read_stdin_json())
        if "--changed" in args:
            return run_changed(read_stdin_json(), root)
        if "--init-baseline" in args or "--update-baseline" in args:
            root = root or find_root(os.getcwd())
            if not root:
                sys.stderr.write("archlint: no %s here or above (or pass --root)\n" % CONFIG_NAME)
                return 1
            cfg = load_config(root)
            (init_baseline if "--init-baseline" in args else update_baseline)(root, cfg)
            return 0
        files = [a for a in args if not a.startswith("--")]
        if not files:
            sys.stdout.write(__doc__)
            return 0
        return run_files([os.path.abspath(f) for f in files], root)
    except Exception as e:  # a crash in a hook must never block the user's work
        sys.stderr.write("archlint: internal error, nothing checked: %r\n" % (e,))
        return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
