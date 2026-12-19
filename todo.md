# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #75 Vendor libs survive a compiler update (request from girlfriend: vendor-libs)
  After a VS update every game's Release link fails (C1047/LNK1257): `vendor/bin/x64-*` box2d.lib, imgui.lib, glad.lib
  (merged into SandCastle.lib by the Librarian step) were built with /GL by the old compiler, and SandCastle.sln has
  no x64 Build.0 lines for imgui, box2d and glad, so a rebuild never refreshes them. Make it not happen again: build
  the vendor libs without /GL (no LTCG objects) and/or have the x64 solution configs build them; say in BUILD.md what
  to rebuild after a VS update. Effort: medium

## Next up
Requests from girlfriend. Engine-source items one at a time.
