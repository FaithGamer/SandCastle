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
- #72 Weak-GPU costs: blocking texture sync, particle pools by capacity (`2026-12-13-1403-request-girlfriend-weak-gpu-stalls.md`)
  (1) A dispatch binding a Texture updated this frame blocks the render thread on glClientWaitSync with no timeout
  (Compute.cpp:1181, Texture.cpp:513-518): use a GPU-side wait (glWaitSync) or a fence checked later. (2) GPU particle
  pools update and draw every slot each frame (GpuParticleSystem.cpp:531-597): make the cost follow the live count
  (indirect draw over a compacted list, or a live-count bound). Each measured before and after. Effort: high
