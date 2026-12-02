# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
- #15 Fix the stray `stb` gitlink (from #11)
  `SandCastle/include/stb` is a gitlink (a submodule with no `.gitmodules`), so every worktree gets it empty and
  `Renderer2D.cpp` won't compile there (`stb/stb_image_write.h` not found). Vendor stb's files into git like the
  other deps (preferred), or else list the folder in `worktree.json`; then make the root CLAUDE.md's "Nothing to
  link" line true. Effort: low
- #9 S9. Brainstorm: the job pool and the dev-build ECS checks (B' and C)
  After: #8 (done). A brainstorm with the user, not a worker: waiting for the user to open it.
- #10 S10. Threading B' and C (engine source)
  After: #9. Tasks from the brainstorm. Also update `rules/threading.md` rule 6 and `sandcastle.md` hard
  rule 6 (from #2). Effort: high
- #12 S12. Retire `C:\dev\template`
  After: #7 done and checked with the user: waiting for the user to try #7 (qa.md). Effort: low
