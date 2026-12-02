# SandCastle project setup: decisions and action plan

Written 2 Dec 2026, from a design session with the user (in `C:\dev\girlfriend`). It is the source for the tasks
below. A planner turns each task into a to-do item; a worker gets its task's text plus the **Decisions** section,
nothing else. The decisions are made: don't discuss them again unless a task proves one wrong (then ask the user).

## Why

madman taught us what breaks when Claude works on a SandCastle game for months:

- madman's `CLAUDE.md` grew to 473 KB (the "File map" was 96% of it). Claude Code loads it whole into every
  session (about 120K tokens), and it drifted from the code (known.md: "CLAUDE.md says the whale's chargeSpeed is
  1.5; whale.json has 1.0").
- 40+ `.md` files at the root. Claude can't tell a live doc from a dead plan.
- Huge files: `DevSys.cpp` 20,128 lines, `UpgradeSys.cpp` 12,561. Headers too: `DevData.h` 2,489 lines, and
  50 to 70% of the big system headers are comments, mostly history.
- `src/util/` (55 files) is a layer that no rule defines.
- The rules were copied by hand from `C:\dev\template` into each project and drifted (template: "no worktrees";
  CodeSpeak workers live in worktrees; the template's newest edits were never committed).
- Threading safety lived in hand-kept lists and comments: 9 worker threads each owned by a system, `WaitAll` at 27
  call sites, a `WarmPools` list of about 45 types, a 60-line comment on push order in `InitSystems.cpp`.

What worked and stays: System / Data / Asset / Component (madman kept the hard rules well), balance in JSON
indexed by int, the engine docs as an index (`SandCastle/CLAUDE.md` + `docs/`).

## Decisions

**Organization**
1. **One SandCastle engine for every game.** No separate engine for new games. Engine changes add to the API; they
   must keep every game building (today: madman, which is public, and girlfriend). If a breaking change is ever
   needed, it is the user's decision then.
2. **Tag every public release.** When a game version goes public (Steam build, demo, playtest), tag the game repo
   (`v<version>`) and tag the SandCastle commit it was built against (`<game>-v<version>`).
3. **SandCastle is a CodeSpeak project** with its own planner. Game workers don't edit `C:\dev\SandCastle`: they
   ask for the engine change, and SandCastle's planner schedules it.
4. **Every new SandCastle game uses the CodeSpeak workflow.** Workers run in git worktrees (the old "no worktree"
   rule is gone).
5. **The master rules, the project scaffold and the tools live in the SandCastle repo.** `C:\dev\template` is
   retired once the scaffold has moved.

**Docs and rules**
6. Project `CLAUDE.md`: under 200 lines. Only project facts, paths, the workflow, and pointers.
7. Shared rules are `.claude/rules/*.md` files with a `paths:` header, so Claude Code loads each one only when
   Claude reads or edits a matching file. The masters live in `SandCastle/rules/`. A script copies them into each
   game's `.claude/rules/sandcastle/`; the copies are never edited by hand.
8. How a feature works goes in a feature note, `.claude/rules/features/<feature>.md`, with `paths:` matching that
   system's files. Not in CLAUDE.md, not as long comments in headers.
9. Tuning numbers live only in the JSON balance files, never copied into docs.
10. Header comments are short: what a method does and what it expects, 1 to 3 lines. History (issue numbers,
    dates, why it changed) goes in git and done.md.
11. The root of a game holds only CLAUDE.md, README and the CodeSpeak files. Live docs go in `docs/`, finished
    plans in `docs/archive/`.

**Code structure**
12. Each system's UI goes in its own file, same class: `XSys.cpp` holds what the game decides, `XSysUi.cpp` what
    the player sees (canvases, bars, pops). A click handler that changes the game stays in `XSys.cpp`; the UI file
    only connects the button to it. `Ui::` calls only in `*Ui.cpp`, `InitUI.cpp` and DevSys.
13. File size limits (first values, can change): about 1,500 lines for a `.cpp`, about 400 for a `.h`.
14. **Split by topic, never by number.** Overflow goes to a topic file of the same class: `UpgradeSysDraft.cpp`,
    `UpgradeSysPickUi.cpp` (keep `Ui` at the end). Never `UpgradeSys2.cpp`, never a helper class in `util/` only to
    get under the limit. The header groups declarations by file under a marker:
    `// ── Draft: UpgradeSysDraft.cpp ──`. Helpers and constants shared by a system's files go in `XSysShared.h`,
    included only by that system's `.cpp` files.
15. A header can't be split (C++ declares a class in one place). A header over its limit, with short comments,
    means the class does too much: split the **system** into two systems. That is the planner's or the user's
    decision; a worker only reports it. Same when a system needs more than 3 or 4 topic files.
16. **Old big files (madman):** a baseline lists them with their size. They may not grow much and never have to
    shrink. A worker never splits or moves old code unless its task says so. The planner schedules a "move" task
    when no other worker is in that system.
17. `util/`: only helpers that keep no state and don't use the ECS, Data or Asset. Anything else is a system.
18. DevSys is split per tab from day 1.
19. A few `#ifdef DEMO` are fine for demo-only features (a wishlist button). No special demo system.

**Checks**
20. `archlint` (a Python script in SandCastle) checks the rules a script can check. Hooks run it, so Claude gets the
    error at once and fixes it in the same turn.
21. Workers never run a full build or link: the user builds, to test several workers' work at once. A worker
    **compiles only the `.cpp` files it changed** (compile only, no link) before it reports.
22. Not doing: a separate data lint (the engine already logs a missing sprite / texture / anim / shader as an error,
    and a JSON load error; every balance file loads at startup), and a check on `Ui::Text("literal")` (the UI rule
    says to use translation keys; that is enough).

**Threading (engine)**
23. **A. Automatic pool warming.** Every component type the code touches through `Entity` is listed when the program
    starts; the engine creates every storage on the main thread before the first frame. **Zero cost per call**
    (the added line compiles to no instruction). This replaces each game's hand-kept `WarmPools` list.
24. **B'. ECS checks in dev builds only.** In Debug and Release, `Entity::Create/Destroy/Add/AddGet/Remove` check
    that no ECS-reading task is running and stop with a clear error and the call site if one is. Compiled out of
    Distrib and Demo: **zero cost in the shipped game**. The game still decides where to wait, with one engine
    call (`Jobs::WaitEcsReaders()`), instead of madman's 9-system wait.
25. **C. One shared job pool** in the engine (`Jobs::Run`, `Jobs::ParallelFor`, a handle to wait on), sized to the
    cores minus main and render, instead of one thread per system.
26. **D. Rule that stays with the game:** an ECS task only reads components. It writes into its own output (on
    Data); the main thread applies the results after the wait.
27. A, B' and C only add to the engine. madman keeps compiling unchanged and adopts them when the user chooses.

## How to run this plan

1. The user adopts the CodeSpeak workflow in `C:\dev\SandCastle` (CodeSpeak's Sessions page, "Adopt the
   workflow") and sets `max_workers` for it to 2. Tooling tasks (S2 to S7) don't touch engine source and may run
   side by side. Engine-source tasks (S8, S10) run one at a time.
2. The user starts SandCastle's planner with this prompt:
   > Read `brainstorms/sandcastle-project-setup.md`. Add its SandCastle tasks (S1 to S12) to todo.md in that order,
   > keeping each task's "After" line, and start S1. Put its madman tasks (M1 to M8) and its CodeSpeak task (C1)
   > in human.md for the user to hand to those projects' planners. Each worker's brief: its task's full text plus
   > the Decisions section.
3. madman's planner gets the madman section: "Read `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md`,
   section madman, and add M1 to M8 to todo.md."
4. The girlfriend tasks (G1 to G4) are done with the user, after S7.

Briefs: a design-heavy task starts as a brainstorm (S9), then becomes worker tasks. Every task says what "done"
is, so the worker knows when to stop and what goes to qa.md.

---

## SandCastle tasks

### S1. SandCastle as a CodeSpeak project; engine CLAUDE.md up to date
- **After:** the user adopted the workflow (step 1 above).
- **Do:**
  - The repo root is `C:\dev\SandCastle` (git root); the engine is `C:\dev\SandCastle\SandCastle`. Adopting the
    workflow makes a root `CLAUDE.md`. Add to it, outside CodeSpeak's marked part: what this repo is (the engine
    plus the shared rules, scaffold and tools for every SandCastle game), the games that use it (madman, public;
    girlfriend, new), and `@SandCastle/CLAUDE.md` so a session at the root gets the engine index.
  - Fill `project.md` from the Decisions above (organization, threading).
  - Engine `SandCastle/CLAUDE.md`:
    - "Real-world client: `C:/dev/meat`" becomes madman (`C:/dev/madman`).
    - Replace "Avoid backwards-compat shims. The engine is single-consumer" with: engine changes add to the API and
      must keep every game building; a breaking change is the user's decision.
    - Git rules: worktrees are fine (CodeSpeak workers); never commit unless asked; release tags (Decision 2).
    - Where the shared rules (`rules/`), the scaffold (`scaffold/`) and the tools (`tools/`) are.
    - Stay under 200 lines.
  - Root CLAUDE.md "Worktrees" part: nothing to link (say so); engine-source tasks one worker at a time.
- **Don't:** change engine code.
- **Done when:** a session started at `C:\dev\SandCastle` has the engine index and the two-games rule in context;
  both CLAUDE.md files are under 200 lines.

### S2. The master rules, `SandCastle/rules/`
- **After:** S1.
- **Do:** write the game-architecture rules as short path-scoped rule files. Sources:
  `C:\dev\template\ARCHITECTURE.md`, `CONVENTIONS.md`, `UI.md` and `CLAUDE.md` **working copies** (they have
  uncommitted edits: JSON templates indexed by int, the shader rules, hard rule 7), madman's `CLAUDE.md` hard rules
  and shader rules, and the Decisions above. Each file starts with its `paths:` header (YAML list of globs,
  relative to the game's root). Proposed set:
  - `sandcastle.md`, **no** `paths:` (always loaded, so keep it under about 40 lines): the four layers, the hard
    rules in one line each, split by topic, the release tags, "engine changes: ask, don't edit the engine", "these
    files are copies: edit them in `C:\dev\SandCastle\rules`".
  - `systems.md` (`src/system/**`, `src/data/**`, `src/asset/**`, `src/component/**`): GameSys lifecycle, Data
    scopes, the hard rules in full, state-bound method names (never `Update`/`FixedUpdate`/`LateUpdate`), signals,
    cross-system access, asset templates from JSON.
  - `ui.md` (`src/**/*Ui.cpp`, `src/InitUI.cpp`): the `Ui::` builder, handles on Data, translation keys
    (`Ui::TextLoc`), what goes in `XSysUi.cpp` vs `XSys.cpp`, and the essentials of the engine's `docs/UI.md`
    (point to it for the rest).
  - `shaders.md` (`assets/shaders/**`): the GLSL undefined-behaviour rules (madman's Shader Rules, as they are).
  - `threading.md` (same paths as `systems.md`): today's rules 6 and 7, then rule D. Mark rules 6 and 7 as
    "replaced by the engine once S8 / S10 land" so the file is easy to update.
  - `files.md` (`src/**`): size limits, split by topic, `XSysShared.h`, header comments, `util/`, register new
    files in the `.vcxproj`, the baseline (Decision 16).
  - `balance.md` (`assets/balance/**`): `id` = texture/anim name, array order = index, numbers live only here.
- **Don't:** copy history or madman-specific content (randomness, protected files, features). Don't change the
  template repo.
- **Done when:** every hard rule of the template's working copy and madman's CLAUDE.md is in exactly one rule
  file; `sandcastle.md` is under about 40 lines; every other file has a valid `paths:` header.

### S3. `archlint`, `SandCastle/tools/archlint/`
- **After:** S1 (may run beside S2).
- **Do:** a Python script, standard library only, with two modes.
  - **File mode** (`--hook`, run by a PostToolUse hook on Edit|Write; reads the hook's JSON on stdin and checks
    only that file):
    - no member data in a `GameSys` subclass (members of nested structs are fine);
    - `Assets::Get` only inside `LoadAssets` or a `Load*` function;
    - `Ui::` only in `*Ui.cpp`, `InitUI.cpp` and `DevSys*`;
    - no state-bound method named `Update` / `FixedUpdate` / `LateUpdate` passed to `PushUpdate` /
      `PushFixedUpdate` / `PushLateUpdate`;
    - no GLSL reserved word as a name in `assets/shaders/*`;
    - no numbered file name (`XSys2.cpp`);
    - size: over the limit only if the file isn't in the baseline; a baseline file may grow by a small margin.
  - **Project mode** (`--changed`, run by a Stop hook; checks only files git sees as changed or new):
    - every `.cpp`/`.h` under `src/` is listed in the `.vcxproj`;
    - the `.claude/rules/sandcastle/` copies match `SandCastle/rules/` (a **warning**, never blocking: an engine
      rule update must not stop a worker that didn't cause it).
  - Output: one short line per problem, file:line, what's wrong, which rule file says so. Problems found: exit 2
    with the text on stderr (Claude Code shows it to Claude). Nothing found: exit 0, no output. In Stop mode,
    exit 0 when the hook input says `stop_hook_active` is true, so it can't loop.
  - Per-project config `archlint.json` (limits, exemptions); baseline `archlint_baseline.json`;
    `--init-baseline` writes it; `--update-baseline` may only lower numbers.
  - Tests: small sample files for each check (pass and fail), runnable with one command.
  - Speed: under a second in file mode.
- **Don't:** check what a compiler checks. Don't block on style.
- **Done when:** each check has a passing and a failing sample; run on madman with an initialized baseline, it
  reports nothing; on a planted violation it reports it with exit 2.

### S4. `compile_check.py` and `worktree_setup.py`, `SandCastle/tools/`
- **After:** S1 (may run beside S2, S3).
- **compile_check.py `<files>`:**
  - Finds MSBuild with `vswhere` (today: Visual Studio 18 Community).
  - Compiles only the given `.cpp` files of the project's `.vcxproj` (`/t:ClCompile /p:SelectedFiles=...`,
    Debug|x64), no link.
  - If the precompiled header isn't built yet in this folder, compiles its source first (the file the `.vcxproj`
    marks as creating the PCH; `npch.cpp` in games, `pch.cpp` in the engine).
  - For a changed `.h`: compiles the `.cpp` of the same name plus up to 5 `.cpp` files that include it.
  - Prints only errors and warnings, file:line. Exit code 0 or 1.
  - Works for a game and for the engine's own `SandCastle.vcxproj`.
- **worktree_setup.py:** run from inside a worktree. Reads `worktree.json` at the project root (folders not in git
  to link to the main checkout, e.g. madman's `art/` and `assets/audio`), makes the Windows junctions
  (`cmd /c mklink /J`), and does nothing for a link already there. `--remove` takes the links away without
  touching their targets. It finds the main checkout with `git worktree list`.
- **Don't:** test in madman's main folder (it would write into the user's build folders). Use a madman worktree
  or a throwaway copy.
- **Done when:** in a madman worktree, `worktree_setup.py` links `art/` and `assets/audio`, and `compile_check.py`
  compiles one changed system `.cpp` (first run builds the PCH, then a single file). Report the times in the note.

### S5. The scaffold moves into SandCastle, `SandCastle/scaffold/`
- **After:** S2.
- **Do:** start from `C:\dev\template`'s **working copy** (keep its uncommitted `DevSys.cpp` credits change).
  - Leave out its `ARCHITECTURE.md`, `CONVENTIONS.md`, `UI.md`, `how_to.md`, `README.md` (the rules replace
    them) and all build output (`bin/`, `x64/`, `Debug/`, `Win32/`, `.vs/`).
  - Placeholders the new-project app fills: `{{PROJECT}}` in file names and contents (`.slnx`, `.vcxproj`,
    `build/*.vdf`, DevSys' distrib paths, `main.cpp` app name), `{{GUID}}`, `{{SANDCASTLE}}` (the engine path in
    the `.vcxproj` include and lib dirs and the `.slnx` project path).
  - Starter `CLAUDE.md` (under 100 lines): project, paths, the engine docs ladder, "the shared rules are in
    `.claude/rules/sandcastle/`", "feature notes go in `.claude/rules/features/`", the root and `docs/` rule.
    Worktrees part: "run `python {{SANDCASTLE}}\tools\worktree_setup.py`; before reporting, run
    `python {{SANDCASTLE}}\tools\compile_check.py <changed files>`; never a full build".
  - Examples of the rules in code: `SettingSys` split into `SettingSys.cpp` + `SettingSysUi.cpp`; DevSys split per
    tab (`DevSys.cpp` + one example tab file).
  - `archlint.json` (default limits), empty `archlint_baseline.json`, `worktree.json` (empty list), `.gitignore`
    (build output, `logfile.txt`, `imgui.ini`, `art/`), `docs/` with a short README.
- **Don't:** delete or change `C:\dev\template` (S12 does that).
- **Done when:** a manual copy with the placeholders filled builds in Visual Studio (the user builds) and opens
  the empty scene; archlint finds nothing in it.

### S6. `sync_rules.py` and the Claude Code settings, `SandCastle/tools/`
- **After:** S2, S3, S4.
- **Do:** `sync_rules.py <project folder>`:
  - Copies `SandCastle/rules/*.md` into `<project>/.claude/rules/sandcastle/`, each with a first line saying it
    is a copy and where the master is. Removes copies whose master is gone. Never touches `.claude/rules/features/`.
  - Writes or merges `<project>/.claude/settings.json` (the shared one, not `settings.local.json`):
    - PostToolUse hook on `Edit|Write`: `archlint --hook`.
    - Stop hook: `archlint --changed`.
    - Permission allowlist: running archlint, compile_check.py, worktree_setup.py and sync_rules.py.
    - Keeps any setting already there.
- **Done when:** run on a scaffold copy, a Claude session there loads `sandcastle.md` at start, loads
  `systems.md` when it opens a system file (Claude Code prints a "Loaded" line), and an edit that breaks a rule
  gets archlint's message back.

### S7. The one-click new-project app
- **After:** S5, S6.
- **Do:** a small window, Python standard library (tkinter), started by double-clicking a file at the root of
  `C:\dev\SandCastle` (e.g. `New SandCastle Project.pyw`, no console window).
  - **Fields:** project name; destination folder (default `C:\dev`, a Browse button); a checkbox **"Set up the
    CodeSpeak workflow"**, ticked by default; a Create button; a box that shows what happened.
  - **It refuses:** an empty name, a name that isn't a valid folder or C++ project name, a target folder that
    exists and isn't empty (an existing **empty** folder is fine: `C:\dev\girlfriend` is one).
  - **Create:**
    1. Copy `scaffold/` to `<destination>\<name>`, fill the placeholders (`{{SANDCASTLE}}` = the SandCastle repo
       the app runs from), new GUIDs.
    2. Run `sync_rules.py` on it.
    3. CodeSpeak ticked: load `C:\dev\codespeak\codespeak\workflow.py` (add `C:\dev\codespeak` to `sys.path`,
       `from codespeak import workflow`; standard library only) and call `workflow.adopt(<folder>)`. It adds
       project.md, todo.md, done.md, human.md, mytodo.md, brainstorms/ and its part of CLAUDE.md, never
       overwriting. Show its problems if any. Then replace the "(To fill in: ...)" line of the CLAUDE.md Worktrees
       part with the scaffold's worktree and compile-check lines. If CodeSpeak isn't found, the checkbox is greyed
       out with a short note.
    4. `git init`, and a first commit "New SandCastle project from SandCastle <short commit>".
    5. Show the next steps: open `<name>.slnx` in Visual Studio and build Debug|x64; with CodeSpeak, start the
       planner.
  - A failure stops at once and says which step failed. Don't delete what was made: say what's there.
- **Done when:** with the user, it creates a throwaway project that builds and runs the empty scene (user), passes
  archlint, and (CodeSpeak ticked) is seen by CodeSpeak as a workflow project. Then the throwaway is deleted (by
  the user).

### S8. Threading A: automatic pool warming (engine source)
- **After:** S1. One engine-source worker at a time.
- **Do:**
  - In `include/SandCastle/ECS/Entity.h`, a class template whose static inline member registers a "create this
    storage" function for its type when the program starts. The list itself is a function-local static (no
    static-init order problem).
  - Touch that member in every template that reaches a type's storage: `View` (each type, the excluded ones
    too), `Add`, `AddGet`, `Get` (both), `Remove`, `GetFirst`, `DestroyAll`, and any other
    `registry.storage<T>()` use.
  - The engine calls `Entity::WarmAll()` on the main thread once, after the game's init and before the first
    frame.
  - Debug builds only: on a thread other than the main thread, `View`/`Get` check that the storage already exists
    (look it up without creating it) and log an error naming the type if not.
  - A test in the `Tests` project.
  - **Prove zero cost:** compare the Release code of a small function calling `Entity::Get<T>()` before and after
    (assembly listing). Put the result in the note.
  - Update `docs/PATTERNS.md` (threading section) and the engine CLAUDE.md line.
- **Don't:** change madman. Its own `WarmPools()` keeps working (warming twice is harmless) until M7.
- **Done when:** the test passes, the assembly shows no added instruction per call, docs updated.

### S9. Brainstorm: the job pool and the dev-build ECS checks (B' and C)
- **After:** S8.
- **Kind:** brainstorm with the user, not a worker.
- **Topics:** the `Jobs` API (`Run`, `ParallelFor`, the handle, marking a task as an ECS reader); pool size;
  `Jobs::WaitEcsReaders()`; where the dev-build checks go and the define that turns them on (Debug and Release,
  not Distrib or Demo); how it reports a wait that slows the frame (madman's wait ledger, `util/Workers.cpp`, in
  the engine's profiler); the `WorkerThread` that stays for the render queue; how madman could move to it later.
  Read madman's `src/util/Workers.h/.cpp` and the comment at the top of `src/InitSystems.cpp`.
- **Done when:** the brainstorm note has the API and the task list for S10.

### S10. Threading B' and C (engine source)
- **After:** S9. Tasks from the brainstorm. Zero cost in Distrib/Demo; nothing removed from the engine API; madman
  compiles unchanged. Docs and `rules/threading.md` updated (rules 6 and 7 replaced).

### S11. (Optional, small) Errors you can't miss in dev builds
- **After:** S1.
- **Do:** in Debug and Release, count the errors the engine logs (missing asset, JSON load error, ...) and show
  the count on screen (e.g. a small red "3 errors, see logfile.txt"). Compiled out of Distrib.
- **Why:** this replaces a data lint (Decision 22): the engine already finds the mistake; this makes sure nobody
  misses it in `logfile.txt`.

### S12. Retire `C:\dev\template`
- **After:** S7 done and checked with the user.
- **Do:** replace its README with "Moved: the scaffold is in `C:\dev\SandCastle\scaffold`, the rules in
  `C:\dev\SandCastle\rules`, new projects come from `New SandCastle Project.pyw`". Commit only if the user says so.
  Deleting the folder is the user's call.

---

## girlfriend tasks (with the user)

### G1. Create girlfriend
- **After:** S7. The user double-clicks the app: name `girlfriend`, destination `C:\dev`, CodeSpeak ticked.
  `C:\dev\girlfriend` exists and is empty, so the app accepts it.

### G2. First build
- The user opens `girlfriend.slnx`, builds Debug|x64, sees the empty scene.

### G3. Test run of the setup
- One worker, one small throwaway task (e.g. add a dev tab that shows the frame time). Check together:
  - `sandcastle.md` is loaded at start; `systems.md` / `ui.md` load when their files are touched.
  - archlint reports a planted mistake, and Claude fixes it in the same turn.
  - The Stop check catches a new file missing from the `.vcxproj`.
  - `worktree_setup.py` and `compile_check.py` work in the worker's worktree.
  - Fix the setup in SandCastle (rules, tools, scaffold), then re-sync.

### G4. The game itself
- A brainstorm with the user fills `project.md` (what the game is, direction).

---

## madman tasks (for madman's planner)

The order matters: M1 first, because M3 to M6 edit the same files.

### M1. Finish the CLAUDE.md file-map move
- The user's fork session ("SandCastle project creation workflow (fork)") moved madman's file map into
  `.claude/rules/features/` (CLAUDE.md 472K → 23K characters). It is **not committed**. The user reviews it and
  says to commit it, or not.

### M2. Tag the public releases
- Ask the user which commit madman's latest public build came from, and which SandCastle commit it used. Tag
  both (Decision 2). madman's CLAUDE.md already says to tag the game's commit; add "and the SandCastle commit it
  was built against".

### M3. Use the shared rules
- **After:** S6, M1.
- Run `sync_rules.py` on madman. Remove the mirrored `ARCHITECTURE.md`, `CONVENTIONS.md`, `UI.md` and the
  "Updating the rules" / "Detailed rules" parts of CLAUDE.md (the rules replace them). Keep madman's own rules in
  its CLAUDE.md (randomness, protected `done.txt`, release tags).
- **Done when:** CLAUDE.md is under 200 lines and nothing from the old mirrors is lost (each hard rule is in a
  rule file).

### M4. archlint with a baseline
- **After:** S3, S6, M3. `archlint --init-baseline` (madman's big files and headers are listed as they are), then
  the hooks from `sync_rules.py`.
- **Don't:** split or shrink any file. **Done when:** archlint reports nothing on today's madman.

### M5. Worktrees and the compile check
- **After:** S4.
- `worktree.json`: `art/` and `assets/audio`. Replace the junction instructions in CLAUDE.md's Worktrees part
  with "run `worktree_setup.py`" and the compile-check line. The "Each worktree builds its own game" line goes.
- In `project.md`, "workers never compile" becomes "workers compile only the files they changed; the user runs
  every full build".

### M6. Engine requests
- Replace "engine changes, one worker at a time" with: "Don't edit `C:\dev\SandCastle`. If a task needs an engine
  change, say so in your note; the planner sends it to SandCastle's planner (see C1)."

### M7. Drop the hand-kept warm list
- **After:** S8, and not close to a release (ask the user). Delete `Workers::WarmPools()` and its list; the
  engine warms every type. Update the `InitSystems.cpp` comment and `rules/threading.md` note.

### M8. Tidy the root
- With the user: list the 40+ root `.md` files; the user says which are live. Live docs go to `docs/`, finished
  plans to `docs/archive/`, CodeSpeak files stay. Fix links that pointed to the old places.

---

## CodeSpeak task (for codespeak's planner)

### C1. Requests between projects
- A game's planner can send an engine request: a file in `~/.codespeak/projects/SandCastle/inbox/`
  (`<YYYY-MM-DD-HHMM>-request-<from project>-<topic>.md`, first line a summary). SandCastle's planner treats it
  like a brainstorm's task: into "Next up", and when the work is merged, a note back in the asking project's inbox.
- Until it exists: the game's planner puts the request in human.md, and the user passes it on.

---

## Later, maybe

- A wildcard in the `.vcxproj` (`<ClCompile Include="src\**\*.cpp" />`) would remove the "register new files"
  rule. Visual Studio sometimes rewrites wildcards when you add a file from the IDE: try it on a scaffold copy
  first.
- madman: move a big system's UI into `XSysUi.cpp` files, one system at a time, when no other worker is in it
  (Decision 16).
- madman: shorten header comments (history out), one system at a time, with other work in that system.
