# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #74 Docs: the smallest safe z gap on a depth-tested layer (`2026-12-14-0030-request-girlfriend-depth-gap-docs.md`)
  RENDERING.md ("Layers") and the Renderer2D / SetLayerSortZ briefs don't say default.vert scales z by uCamZoom and
  uReduction before the depth test: too small a z gap rounds to one 24-bit depth value and the quad drawn after is
  hidden (girlfriend's bubble text). Done when RENDERING.md states the smallest safe gap, with the formula for a
  camera's planes and zoom, and why. Docs and briefs only. Effort: low

## Next up
Requests from girlfriend. Engine-source items one at a time.
