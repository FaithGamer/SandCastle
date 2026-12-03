# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #35 Physics stats getter and two DynamicBody calls (girlfriend's request
  `2026-12-02-2316-request-girlfriend-physics-stats-and-body-calls.md`)
  A Physics stats getter: last step's Box2D time, bodies, awake bodies, shapes, contacts, islands (so girlfriend's
  burn tab drops b2World_GetProfile / GetCounters / GetAwakeBodyCount). `DynamicBody::SetAwake` and
  `DynamicBody::GetPointVelocity(worldPoint)` (so BurnSys drops b2Body_SetAwake / b2Body_GetWorldPointVelocity).
  Reply to girlfriend when done. Effort: medium · started: [#35 Physics stats and two DynamicBody calls](#local_896248d4-a79e-4645-9be7-a5eaea7ecf2b)
- #38 SetScope as the rule for state-bound Data (girlfriend's request
  `2026-12-03-1150-request-girlfriend-setscope-as-the-rule.md`; the user: SandCastle rules how every game is made)
  `rules/systems.md`: a system whose Data lives with a state uses `SetScope`; manual CreateData/DeleteData only for
  app-wide Data, with a comment saying why. PATTERNS.md "Data scope" says the same (not "an option"). An archlint
  check if it fits (CreateData/DeleteData inside a Push* state callback handler). The scaffold's example systems use
  SetScope. Check madman with the new archlint check and list what it finds under Follow-up tasks (the planner sends
  madman a request). Nice to have: a documented recipe for a state transition with a visual fade. Reply to
  girlfriend. Effort: medium · started: [#38 SetScope as the rule](#local_6e14c7b1-9908-47bc-8348-b2d7afe03e5a)

## Next up
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
Requests from girlfriend (3 Dec). Engine-source items one at a time.
- #36 An exact physics-step callback (girlfriend's request `2026-12-02-2332-request-girlfriend-exact-step-callback.md`)
  Say whether creating bodies inside `Physics::GetStepSignal()` listeners is safe (and document it in the header), or
  add a callback that runs at an exact physics step before the next one, so girlfriend #14's deterministic testbed
  spawns on exact step counts. Done when the brief or header says which. Reply to girlfriend. Effort: medium
- #37 Letterbox crop wrong on fixed-height layers; layer height that follows the window (girlfriend's request
  `2026-12-02-2338-request-girlfriend-layer-crop-and-resize.md`)
  Bug: default.frag's uCropMask compares gl_FragCoord in layer pixels with a pad in window pixels, so a fixed-height
  layer crops the wrong rows when the window height isn't the render area's (Steam Deck, 16:10). Done when the crop
  is right on a layer shorter than the window. Nice to have: an AddLayer option whose height follows window height /
  art scale on resize. Reply to girlfriend. Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
