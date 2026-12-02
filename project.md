# SandCastle

What this project is and where it's going (for a game: the game design document). This file is yours: Claude reads
it, and edits it only when you ask.

## What it is

SandCastle is a C++ 2D game engine (OpenGL 3.3, SDL3, EnTT, Box2D v3, miniaudio), built as a static library, plus
what every SandCastle game shares: the master rules, the new-project scaffold and the tools (archlint,
compile_check, worktree_setup, sync_rules, the new-project app).

Games that use it: **madman** (public) and **girlfriend** (new).

## Direction

- One engine for every game, kept in step with all of them.
- New games start from the scaffold, with the CodeSpeak workflow and the shared rules from day 1.
- Threading made safe by the engine instead of hand-kept lists: automatic pool warming, dev-build ECS checks, one
  shared job pool.

## Decisions

Full text and reasons: `brainstorms/sandcastle-project-setup.md` (2 Dec 2026).

**Organization**
- One SandCastle engine for every game. Engine changes add to the API and must keep every game building (today
  madman and girlfriend). A breaking change is the user's decision.
- Tag every public release: the game repo `v<version>`, and the SandCastle commit it was built against
  `<game>-v<version>`.
- SandCastle is a CodeSpeak project with its own planner. Game workers don't edit this repo: they ask for the
  engine change, and SandCastle's planner schedules it.
- Every new SandCastle game uses the CodeSpeak workflow; workers run in git worktrees.
- The master rules (`rules/`), the scaffold (`scaffold/`) and the tools (`tools/`) live in this repo, at its root.
  `C:\dev\template` is retired once the scaffold has moved.

**Threading (engine)**
- A. Automatic pool warming: every component type the code touches through `Entity` is listed at startup, and the
  engine creates every storage on the main thread before the first frame. Replaces each game's `WarmPools` list.
- B'. ECS checks in dev builds only: in Debug and Release, `Entity::Create/Destroy/Add/AddGet/Remove` stop with a
  clear error and the call site if an ECS-reading task is running. Compiled out of Distrib and Demo. The game
  decides where to wait with `Jobs::WaitEcsReaders()`.
- C. One shared job pool in the engine (`Jobs::Run`, `Jobs::ParallelFor`, a handle to wait on), sized to cores
  minus main and render, instead of one thread per system.
- D. Stays with the game: an ECS task only reads components; it writes into its own output, and the main thread
  applies the results after the wait.
- A, B' and C only add to the engine: madman keeps compiling unchanged and adopts them when the user chooses.
