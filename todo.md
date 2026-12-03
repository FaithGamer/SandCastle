# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
Requests from girlfriend (3 Dec). Engine-source items one at a time.
- #39 States::Set safe while OnImGui reads scoped Data (girlfriend's request
  `2026-12-03-1215-request-girlfriend-state-change-render-sync.md`)
  OnImGui runs on the render thread with no sync to state changes: a dev panel reading a scoped Data (GetFirst) can
  read freed or half-built memory while `States::Set` deletes or creates it. girlfriend works around it with
  `Renderer2D::Instance()->Wait()` before each Set. Suggestion: SetState (or the scope's create/delete) waits for the
  render thread or holds the ImGui mutex when a scope changes. Done when a game can switch states from anywhere and
  no OnImGui overlaps scoped Data being created or deleted. Must not make madman change. Reply to girlfriend.
  Effort: high
- #37 Letterbox crop wrong on fixed-height layers; layer height that follows the window (girlfriend's request
  `2026-12-02-2338-request-girlfriend-layer-crop-and-resize.md`)
  Bug: default.frag's uCropMask compares gl_FragCoord in layer pixels with a pad in window pixels, so a fixed-height
  layer crops the wrong rows when the window height isn't the render area's (Steam Deck, 16:10). Done when the crop
  is right on a layer shorter than the window. Nice to have: an AddLayer option whose height follows window height /
  art scale on resize. Reply to girlfriend. Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
