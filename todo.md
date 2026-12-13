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
- #73 GPU particles as instanced quads, no geometry shader (#72's follow-up)
  GPU particle pools expand each live particle into a quad in a geometry shader (`GpuParticleSystem.cpp`), slow on AMD
  GPUs such as the Steam Deck's. Draw instanced quads instead. Done when Tests/src/WeakGpuBench.h's "span" times drop
  and the picture is the same (blend order, overlaps). Effort: high
