# SandCastle: for you

Tasks for the user that aren't trying something (that's qa.md) and that Claude can't do: make an asset, get a key,
OK a cleanup. Newest first, one "- " bullet each, from workers' notes. Only the planner writes this file.

- #51: driver smoke test before #52 (compute core) starts: run a Debug and a Distrib build on the Steam Deck and
  on an Intel GPU machine; logfile.txt says a 4.6 (or at least 4.3) context was created, the game draws normally,
  and no GL error lines show. Tell the planner when it's done.
- #51: project.md (your file) still says "OpenGL 3.3" on line 8: change it to 4.3+ if you like.
- #17: make .slnx and .sln files open in Visual Studio 18: in File Explorer, right-click any .slnx, "Open with" >
  "Choose another app", pick Visual Studio 2026 (or "Choose an app on your PC" >
  `C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/devenv.exe`), tick "Always". Same for a .sln.
  Or uninstall VS 2022 if you no longer need it.
- #15: delete `C:/dev/stb-old-sandcastle` (the old 12 MB stb clone) once your next IDE build works.
