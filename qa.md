# SandCastle: to try

Newest first. Only the planner writes this file.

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
