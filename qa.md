# SandCastle: to try

Newest first. Only the planner writes this file.

## #23 PhysicsBench scripted run
- #23: in `Tests/src/main.cpp`, in place of the active test, write `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls);`,
  build Tests in Release|x64 and run. After 10 s simulated, console and logfile.txt show a "PhysicsBench run:" block
  (box2d step, engine fixed, snapshot, transform sync, per sim-second, end counts); box2d avg near 1.43 ms at dt 0.01.
  Also try `PhysicsBenchShape::Polygon2D` and `Boxes`: much slower, more contacts. Keep the numbers: they're the
  "before" for #24-#29.
- #23: `PhysicsBench();` (interactive): new "hulls", "6 boxes", "polygon2D" emitter buttons; the window shows shapes
  and contacts.

## #22 ECS check hint
- #22: in a game's Debug build, call `Entity::Create()` from a system's OnImGui: the ECS check error names OnImGui
  and says to queue the change and apply it in Update.

## #18 Open in Visual Studio button
- #18: make a project with `New SandCastle Project.pyw`, click "Open in Visual Studio": it opens in VS 18.

## #17 Latest Visual Studio
- #17: double-click `New SandCastle Project.pyw`, make a project, open its .slnx: it opens in the latest Visual
  Studio (after the association change in human.md) and builds Debug|x64.

## #16 The dev-build ECS checks
- #16: build Tests in Debug|x64, uncomment `EcsChecksTest();` in `Tests/src/main.cpp` (comment out `Benchmark2();`),
  run it: the log ends with "--ECS checks: 20 passed, 0 failed--". The red "ECS check failed: ..." lines before it are
  expected (failures tested on purpose). Do the same in Release|x64.
- #16: build madman in Debug and Release: it builds and runs as before.

## #10 The job pool
- #10: build the engine (x64-Debug) and Tests; in `Tests/src/main.cpp` comment out `Benchmark2();`, uncomment
  `JobsTest();`, run Tests. The log should end with "--Job pool: 42 passed, 0 failed--" (37 in a Distrib build).
- #10: build madman as usual: it builds and runs unchanged; its log shows "Job pool: 16 threads." at startup.
- #10 (optional): in a game's DevSys OnImGui call `Jobs::ShowImGui();` to see the Jobs window (empty until jobs are
  waited with "Record waits" on).

## #11 Error count in dev builds
- #11: build madman in Debug, rename one asset reference to a name that doesn't exist (a sprite name in code or a
  .anim), run it: a red "1 error, see logfile.txt" (or more) shows in the top-right corner, also after F10 hides
  ImGui. Undo the rename: no count. A Distrib build shows nothing.

## #8 Automatic pool warming
- #8: build the Tests project (Debug|x64), uncomment `PoolWarmTest();` in `Tests/src/main.cpp` (comment out
  `Benchmark2();`), run it: the log ends with "Pool warming: N passed, 0 failed", and shows exactly one expected
  error about `PoolWarmTests::Cold` (the Debug check, tested on purpose). In Release, the same with no error.
- #8: build madman (Debug and Release): it compiles unchanged, and its log shows "Component storages warmed: N types."
  at startup.

## #7 The one-click new-project app
- #7: try a bad name (`my game`) and a non-empty folder: it refuses with a short reason.

## #6 sync_rules.py
- #6: copy `scaffold/` somewhere, fill its placeholders, `git init`, run
  `python C:/dev/SandCastle/tools/sync_rules.py <that folder>`, open Claude Code there and accept the trust dialog.
  Check that `sandcastle.md` loads at start, that `systems.md` loads ("Loaded" line) when you open
  `src/system/MainSys.cpp`, and that adding `Ui::Text("x");` to `MainSys.cpp` brings back archlint's
  "Ui:: call outside a UI file" message.

## #5 The scaffold
- #5: make a test copy of `C:/dev/SandCastle/scaffold`. Replace `{{PROJECT}}` in file names and contents with a name,
  `{{GUID}}` with a new GUID and `{{SANDCASTLE}}` with `C:/dev/SandCastle`. Open the .slnx in Visual Studio and build
  Debug|x64: it should build and open the empty scene. Hover the top-right icon: the settings panel should read
  "Fullscreen", "FPS Max." and "Quit", and the volume, mute, fullscreen and FPS buttons should work.
- #5: in that copy, open the dev window and use the export tab with a Distrib build: `build/<name>/` should get the
  exe, credits.txt and assets.

## #3 archlint
- #3: run `python tools/archlint/tests/test_archlint.py` in `C:\dev\SandCastle`: it should end with "OK" (23 tests).
- #3: in a copy of madman (not the real folder), put `{}` in an `archlint.json` at its root, run
  `python C:/dev/SandCastle/tools/archlint/archlint.py --init-baseline`, then add `Ui::Text("x");` to a function in
  `src/system/BallSys.cpp` and run `python C:/dev/SandCastle/tools/archlint/archlint.py src/system/BallSys.cpp`:
  it should name that line and say ui.md.

## #4 compile_check.py and worktree_setup.py
- #4: in a madman worktree, put `{"links": ["art", "assets/audio"]}` in `worktree.json` at the root and run
  `python C:/dev/SandCastle/tools/worktree_setup.py`: art/ and assets/audio appear as links; `--remove` takes them
  away and the main checkout's folders are untouched.
- #4: in that worktree, `python C:/dev/SandCastle/tools/compile_check.py src/system/BallSys.cpp -v`: the first run
  builds the PCH, then a single file in about 4 s; add a typo and it prints `src\system\BallSys.cpp:<line>: error ...`
  and exits 1.

## #2 The master rules
- #2: read `rules/sandcastle.md` and check the 13 one-line hard rules read right to you.

## #1 SandCastle as a CodeSpeak project
- #1: start a new Claude session at `C:\dev\SandCastle` and ask "which games use this engine, and can I change an
  engine API freely?": it should name madman and girlfriend and say changes must keep both building.
