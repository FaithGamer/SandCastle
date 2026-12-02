# {{PROJECT}}

A 2D game on the SandCastle engine (C++, ECS).

## Project

TODO: describe the game.

## Paths

- Project: this repo. Assets: `assets/` (textures, anims, fonts, audio, shaders, localized text, balance JSON).
- Engine: `{{SANDCASTLE}}\SandCastle`. When you need to know how the engine works, climb this ladder:
  1. **Docs first**: its `CLAUDE.md` (the index), then `docs/`: `PATTERNS.md` (singletons, ECS, signals, init
     order), `UI.md` (read before any UI work), `ASSETS.md` (file types, hot reload, localization), `RENDERING.md`
     (layers, materials, render thread), `MODULES.md` (header to class map), `BUILD.md` (configs, defines).
  2. **Header briefs**: every public class and method in `include/SandCastle/` has a `/// @brief`. Open the header;
     don't grep.
  3. **Source** (`src/`): only when the behaviour is unclear or undocumented.
- Engine changes: ask for them, never edit the engine from here. SandCastle's planner schedules them.

## Rules

- The shared SandCastle rules are in `.claude/rules/sandcastle/`. They load by themselves when you read or edit a
  matching file. They are copies: never edit them here (the masters are in `{{SANDCASTLE}}\rules\`).
- How a feature works goes in a feature note, `.claude/rules/features/<feature>.md`, with a `paths:` header matching
  that system's files. Not in this file, not as long comments in headers.
- Tuning numbers live only in `assets/balance/*.json`, never copied into docs.
- The root holds only `CLAUDE.md`, `README.md` and the CodeSpeak files. Live docs go in `docs/`, finished plans in
  `docs/archive/`.

## Central files

- `src/main.cpp`: engine settings, version, camera, render layers, RNG seed, the `Init*()` calls.
- `src/InitSystems.cpp`: `Systems::Push<...>()`, in update order.
- `src/InitUI.cpp`: fonts, frame templates, button and canvas contexts.
- `src/InitStates.cpp`, `src/state/GameState.h`: the game-wide state machine.
- `src/InitInputs.cpp`: input maps and bindings. `src/InitAudio.cpp`: audio channels.
- `src/system/MainSys.cpp`: the entry system; sets `GameState::Run` in `PostStart`.
- `src/system/SettingSys*.cpp`: the settings menu, the example of app-scoped Data, save/load, and a system split
  into `SettingSys.cpp` (what the game decides), `SettingSysUi.cpp` (what the player sees) and
  `SettingSysShared.h`.
- `src/system/DevSys*.cpp`: the ImGui dev window, one file per tab (`DevSysExport.cpp`: packages the Distrib build).

## Git

- Never commit unless asked (a CodeSpeak worker's brief asks it to).
- Release tags: see `.claude/rules/sandcastle/sandcastle.md`.

## Worktrees and building

- In a new worktree, run `python {{SANDCASTLE}}\tools\worktree_setup.py`: it links the folders that aren't in git
  (listed in `worktree.json`). Run it with `--remove` before the worktree goes.
- Before reporting, run `python {{SANDCASTLE}}\tools\compile_check.py <changed files>`: it compiles only those
  files (no link, Debug|x64) and prints errors and warnings as file:line. Fix them first.
- Never a full build or a link: the user builds in Visual Studio, to test several workers' work at once.
- Every new `src/` file goes in `{{PROJECT}}.vcxproj` in the same change.
