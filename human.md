# SandCastle: for you

Tasks for the user that aren't trying something (that's qa.md) and that Claude can't do: make an asset, get a key,
OK a cleanup. Newest first, one "- " bullet each, from workers' notes. Only the planner writes this file.

- #17: make .slnx and .sln files open in Visual Studio 18: in File Explorer, right-click any .slnx, "Open with" >
  "Choose another app", pick Visual Studio 2026 (or "Choose an app on your PC" >
  `C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/devenv.exe`), tick "Always". Same for a .sln.
  Or uninstall VS 2022 if you no longer need it.
- #16: run `python C:/dev/SandCastle/tools/sync_rules.py` on madman and on girlfriend (or ask their planners), so
  they get the new `threading.md` rule 6 and `sandcastle.md` rule 6.
- #16: tell madman's planner: set `SC_ECS_CHECKS` in madman's Debug and Release when it moves its readers to the
  job pool (move notes in `C:/dev/SandCastle/brainstorms/jobs-and-ecs-checks.md`); until then its WorkerThread
  readers aren't checked.
- #9: hand to girlfriend's planner: set `SC_ECS_CHECKS` in girlfriend's Debug and Release (after #16 lands).
- #15: delete `C:/dev/stb-old-sandcastle` (the old 12 MB stb clone) once your next IDE build works.
- #8: tell madman's planner (for M7): the engine now warms every component storage itself, so madman can drop
  `Workers::WarmPools()` and its list.
- #3: hand to madman's planner (for M4): add `archlint.json` and run `archlint.py --init-baseline`. With the defaults
  it baselines 76 files (44 over the size limit, 3,018 `Ui::` calls outside UI files, 16 `Assets::Get` outside Load*).
- #4: hand to madman's planner: commit a `worktree.json` with `{"links": ["art", "assets/audio"]}` at madman's root,
  so `tools/worktree_setup.py` works there.
- #4: hand to madman's planner (you chose to fix it): madman's Debug|x64 can't compile `src/system/DevSys.cpp`
  (C1128, needs /bigobj). Add `/bigobj` to madman.vcxproj's Debug|x64 ClCompile AdditionalOptions (next to
  `/utf-8`); check whether the other configs need it too. For your own Debug builds (compile_check adds it itself).
- Setup plan: hand C1 (requests between projects) to codespeak's planner: "Read
  `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md`, section CodeSpeak task, and add C1 to todo.md."
- Setup plan: hand M1 to M8 to madman's planner: "Read `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md`,
  section madman, and add M1 to M8 to todo.md." (M1 first: M3 to M6 edit the same files.)
