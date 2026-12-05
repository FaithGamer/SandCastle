# archlint

Checks the SandCastle game rules a script can check, so Claude gets the error at once and fixes it in the same
turn. Python 3, standard library only. A project is checked only if it has an `archlint.json` at its root (the
nearest one above the file wins); the engine's own sources never are.

## Run it

| Command | What it does |
|---|---|
| `python archlint.py --hook` | PostToolUse hook (`Edit\|Write`): reads the hook JSON on stdin, checks that one file. |
| `python archlint.py --changed` | Stop hook: reads the hook JSON on stdin, checks the files git sees as changed or new, the `.vcxproj` listing and the shared rule copies, and runs the game's own check scripts on the changed files. Exits 0 at once when `stop_hook_active` is true. |
| `python archlint.py <files...>` | Checks the given files (a manual run), the game's own check scripts too. |
| `python archlint.py --init-baseline [--root <dir>]` | Writes `archlint_baseline.json` from the whole project. |
| `python archlint.py --update-baseline [--root <dir>]` | Rewrites the baseline, only ever lowering its numbers (and dropping what's fixed). |

Problems: one line each on stderr, `file:line: what's wrong (rule file)`, exit 2 (Claude Code shows it to Claude).
Nothing found: no output, exit 0. A crash prints one line and exits 1 (never blocks).

Hook commands (S6 writes them into each game's `.claude/settings.json`):

```json
"PostToolUse": [{ "matcher": "Edit|Write", "hooks": [{ "type": "command",
    "command": "python C:/dev/SandCastle/tools/archlint/archlint.py --hook" }] }],
"Stop": [{ "hooks": [{ "type": "command",
    "command": "python C:/dev/SandCastle/tools/archlint/archlint.py --changed" }] }]
```

## The checks

| Id | Files | Rule | Rule file |
|---|---|---|---|
| `gamesys-member` | `src/**` | No member data in a `GameSys` subclass. Methods, nested types (and their members), `using`, `static constexpr` / `static const` constants and `Signal<...>` members (lifetime events, `member_types_allowed`) are fine. | systems.md |
| `assets-get` | `src/**` | `Assets::Get` only inside `LoadAssets` or a `Load*` function (lambdas inside one count). `Assets::Get<Textual>` is allowed anywhere (`assets_get_types_allowed`: text follows the language). `Init*.cpp` is exempt by default. | systems.md |
| `ui-call` | `src/**` | `Ui::` only in `*Ui.cpp`, `InitUI.cpp` and `DevSys*` (`ui_files`). | ui.md |
| `update-name` | `src/**` | No method named `Update` / `FixedUpdate` / `LateUpdate` passed to a `Push*` state callback (it would override `System::Update`). | systems.md |
| `data-scope` | `src/**`, only with `"data_scope": true` | No `CreateData()` / `DeleteData()` inside a method passed to a `Push*` state callback (`PushEnter(GameState::Run, &XSys::OnEnterRun)`, defined in the same file): state-bound Data uses `SetScope` in `LinkCallbacks`. In a file that calls `SetScope`, no `CreateData` / `DeleteData` at all. App-wide Data created in `OnStart` is fine, and so is session Data created / deleted in an event handler (new game, quit to menu) or a method it calls. Calls hidden in a helper, or a handler defined in another file, aren't seen. | systems.md |
| `glsl-reserved` | `assets/shaders/**` (`.vert` `.frag` `.geom` `.glsl` `.comp` `.tesc` `.tese`) | No GLSL reserved word (`active`, `filter`, `input`, `sample`...) used as a name. Goes by the shader's `#version` (none = 110): words a later GLSL made keywords aren't flagged from that version on (4.00: `double`, `dvec*`, `patch`, `sample`, `subroutine`, `precise`; 4.20: image types, `coherent`, `volatile`, `restrict`, `readonly`, `writeonly`; 4.30: `buffer`, `shared`), so a `#version 430` compute shader with image load/store and SSBOs passes. | shaders.md |
| `numbered-name` | `src/**` | No numbered file name (`XSys2.cpp`). Encoding / math names (`Utf8`, `Vec2`...) are allowed (`numbered_allow`). Never baselined. | files.md |
| `size` | `src/**` | `.cpp` over 1,500 lines, `.h` over 400 (`limits`). A baseline file may grow by `max(50 lines, 2%)` (`baseline_margin`). | files.md |
| `vcxproj` | changed `src/**` | Every changed or new `.cpp` / `.h` is listed in a `.vcxproj` at the project root. `--changed` only. | files.md |
| `rules-copy` | `.claude/rules/sandcastle/` | The copies match the master `rules/` (a copy may carry one added line, its "this is a copy" note). A **warning**: exit 0, shown to the user, never blocks. `--changed` only, and only when both folders exist. | sandcastle.md |

Comments and string literals are ignored. Nothing a compiler checks, nothing about style.

## archlint.json

Every key is optional; these are the defaults. Dictionaries merge with the defaults key by key.

```json
{
  "src_dirs": ["src"],
  "shader_dirs": ["assets/shaders"],
  "limits": { ".cpp": 1500, ".h": 400 },
  "baseline_margin": { "lines": 50, "percent": 2 },
  "ui_files": ["*Ui.cpp", "InitUI.cpp", "DevSys*"],
  "member_types_allowed": ["Signal"],
  "assets_get_types_allowed": ["Textual"],
  "numbered_allow": ["Vec[234]*", "Mat[234]*", "Int128*", "Utf8*", "Utf16*", "Utf32*", "Md5*", "Sha1*",
                     "Sha256*", "Base64*", "Float16*", "Crc32*"],
  "ignore": [],
  "exempt": { "assets-get": ["Init*.cpp"] },
  "data_scope": false,
  "rules_master": null,
  "rules_copy_dir": ".claude/rules/sandcastle",
  "checks": []
}
```

- Globs match the path from the project root (`src/system/DevSys.cpp`); a glob without `/` also matches the file
  name alone.
- `ignore`: files never checked. `exempt`: `{check id: [globs]}`, files one check skips.
- `data_scope`: turns the `data-scope` check on. Off by default: madman predates the SetScope rule and keeps its
  manual pattern. The scaffold (every new game) and girlfriend turn it on.
- `rules_master`: the master rules folder; default `rules/` at the SandCastle repo root (next to `tools/`).
- `checks`: the game's own check scripts, see below. Empty by default: nothing extra runs.

## A game's own checks

A game can add checks of its own (girlfriend's palette colours, say) by naming scripts in `archlint.json`. They run
through the shared Stop hook, so the game's `.claude/settings.json` needs nothing more.

```json
{
  "checks": [
    "tools/palette_lint.py",
    { "script": "tools/level_lint.py", "args": ["--strict"], "timeout": 30 }
  ]
}
```

An entry is the script's path (from the project root, or absolute), or `{"script", "args", "timeout"}`: `args` go
before `--changed`, `timeout` is in seconds (default 60).

**When it runs:** in `--changed` mode (the Stop hook) and in a manual run, once per script, when at least one file
is changed (or given). Not in `--hook` (per edit: too often for a script that may be slow). Files matching `ignore`
aren't passed; the baseline doesn't apply (a script keeps its own exemptions).

**The contract:**

- **Run as** `python <script> [args...] --changed <file> <file>...` (a `.py` / `.pyw` with archlint's own Python;
  any other file is run directly), with the working folder at the project root, and `ARCHLINT_ROOT` set to it.
- **Files**: every changed or new file git sees (not only `src/`): root-relative, forward slashes. The script checks
  the ones it cares about and skips the rest. A very long list is split over several runs.
- **Exit 0**: nothing found (any output is ignored).
- **Exit 2**: problems. Every non-empty line it prints (stdout or stderr) is reported as is, with archlint's own, and
  blocks the same way (exit 2, Claude fixes it in the turn). Write them like archlint's:
  `file:line: what's wrong (rule file)`.
- **Anything else** (the script is missing, can't start, crashes, takes longer than its timeout, exits 1 or 3...):
  never blocks. archlint adds one warning line for that script, with why (`not found`, `exit 1: <last line it
  printed>`, `timed out after 60s`), shown to the user like the rule-copy warning (and listed with the problems when
  there are some), and carries on with its other checks. So a bad path or a broken script can't stop every session;
  it's said once per Stop, until someone fixes it. A malformed `checks` entry is a warning too.

A minimal script:

```python
import sys

files = sys.argv[sys.argv.index("--changed") + 1:]
bad = []
for path in files:
    if not path.startswith("src/"):
        continue
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            if "Color::White" in line:
                bad.append("%s:%d: use a palette slot, not Color::White (palette.md)" % (path, n))
if bad:
    print("\n".join(bad), file=sys.stderr)
sys.exit(2 if bad else 0)
```

## archlint_baseline.json

Old files that already break a rule: per file, `lines` (a file over its size limit) and a count per check. A file
may keep up to that many breaks of a check; one more and archlint reports the breaks on the lines changed since
`HEAD` (git), else all of them with "baseline allows N, now M". `--init-baseline` writes it from scratch;
`--update-baseline` only lowers numbers, so a fixed break can't come back.

## Tests

```
python tools/archlint/tests/test_archlint.py
```

Sample files for each check (pass and fail) are in `tests/samples/`; size, baseline, hook, Stop-mode and game-check
tests build throwaway projects (and git repos) in the temp folder.
