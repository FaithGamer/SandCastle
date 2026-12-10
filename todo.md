# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
Requests from girlfriend. Engine-source items one at a time.
- #64 Ui::LoadBar fails clearly on an unknown frame texture (`2026-12-10-1610-request-girlfriend-loadbar-null-frame.md`)
  Ui::SetFrame only logs a missing frame template, then Ui::LoadBar crashes on the null frame (access violation at
  0x8). Done when a load bar made with an unknown frame texture doesn't crash (skipped bar or clear assert) and the
  log names the missing frame; check the other frame users (UiFrame, buttons) for the same null. Effort: low
- #65 A setting to hide the on-screen error count (`2026-12-10-1815-request-girlfriend-error-count-off.md`)
  Renderer2D's DrawErrorCount draws "N errors, see logfile.txt" whenever Log::ErrorCount() > 0, with no way off. Add a
  switch a game sets (EngineSettings key or a call), default on; off draws nothing (count and log stay). Done when a
  game can turn it off, with a /// @brief (girlfriend then sets it off in its main.cpp). Effort: low
