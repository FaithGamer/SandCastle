# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #60 Indirect compute dispatch (`2026-12-08-2223-request-girlfriend-indirect-dispatch.md`)
  A dispatch whose group counts come from a GPU buffer (glDispatchComputeIndirect), queued like the others, reading a
  buffer written by an earlier dispatch (barrier). girlfriend's GPU liquid only knows its live particle count on the
  GPU. Done when a game can queue one, with a /// @brief and a test in Tests/. Effort: medium

## Next up
Requests from girlfriend. Engine-source items one at a time.
- #61 Body inertia and angular impulse (`2026-12-08-2223-request-girlfriend-liquid-body-inertia.md`)
  A getter for a body's rotational inertia, and an angular impulse and/or an impulse at a world point, with a
  /// @brief on each. girlfriend's liquid turns the objects it touches and guesses a box's inertia today. Effort: low
- #62 Show/hide a sprite entity (`2026-12-08-2223-request-girlfriend-sprite-show-hide.md`)
  A flag or a call to hide a sprite entity and show it again without destroying it, with a /// @brief. girlfriend's
  liquid canvas sprite is destroyed and remade when there's no liquid. Effort: low
