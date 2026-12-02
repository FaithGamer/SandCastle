---
paths:
  - "src/**"
---

# Source files

## Register new files

Whenever you create a `.h` or `.cpp` under `src/`, add it to the game's `.vcxproj` in the same change:
`<ClCompile Include="...">` for a `.cpp`, `<ClInclude Include="...">` for a `.h`. The MSVC build only sees listed
files: an unlisted `.cpp` silently doesn't compile, an unlisted `.h` breaks a transitive include. Grep the `.vcxproj`
for the name before you report.

## Size limits

About **1,500 lines** for a `.cpp`, about **400** for a `.h` (first values; the game's `archlint.json` holds the
current ones).

## Split by topic, never by number

- Overflow goes to a topic file of the **same class**: `UpgradeSysDraft.cpp`, `UpgradeSysPickUi.cpp` (`Ui` stays at
  the end). Never `UpgradeSys2.cpp`; never a helper class in `util/` just to get under the limit.
- The header groups declarations by file under a marker: `// ── Draft: UpgradeSysDraft.cpp ──`.
- Helpers and constants shared by a system's files go in `XSysShared.h`, included only by that system's `.cpp` files.
- A header can't be split (a class is declared in one place). A header over its limit, with short comments, means the
  class does too much: the **system** must become two systems. So does a system needing more than 3 or 4 topic files.
  That's the planner's or the user's call: report it, don't do it.
- DevSys is split per tab from day one (`DevSysAudio.cpp`, ...).

## The baseline (old big files)

Old files already over the limit are listed with their size in the game's `archlint_baseline.json`. They may not grow
much and never have to shrink. Never split or move old code unless your task says so: the planner schedules a "move"
task when no other worker is in that system.

## Header comments

Short: what a method does and what it expects, 1 to 3 lines. No history (issue numbers, dates, why it changed): that
goes in git and `done.md`. How a feature works goes in its feature note, `.claude/rules/features/<feature>.md`, with
`paths:` matching the system's files.

## `util/`

Only helpers that keep no state and don't use the ECS, a Data or an Asset. Anything else is a system.

## Demo builds

A few `#ifdef DEMO` are fine for demo-only features (a wishlist button). No special demo system.

## Style

- Indent with tabs (the game's `.editorconfig` sets it). Allman braces for functions and types; one-liners fine for short
  lambdas and single-statement `if`.
- `npch.h` brings in `<SandCastle/SandCastle.h>` and `using namespace SandCastle;`: don't re-include or
  forward-declare engine types.
- Minimal comments: rules, invariants, a non-obvious "why". No trailing comments at the end of code lines.
- No magic numbers in logic: a tuned value is in a balance file (`balance.md`); a fixed one is a named
  `static constexpr` at the top of the `.cpp`.
