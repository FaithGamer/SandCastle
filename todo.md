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
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms.
- #32 Why Box2D on Jobs gains only 1.3x (note 19's pool gained 1.7x) (from #25)
  Suspects: every multi-ticket ParallelFor wakes all 16 pool threads (notify_all), a condition-variable wake per
  task (~10-20 a step), one allocation per task. First the user's runs at physicsWorkers 1, 2, 8 (qa.md) show the
  curve. Done when box2d per sim-second at 4 workers is near 60 ms, or the reason is known. Engine (Jobs.cpp,
  Physics.cpp). Effort: high
- #26 Teleports: kinematic bodies follow with `b2Body_SetTargetTransform` once per physics step; DynamicBody teleport
  wakes the body (notes 21, 22; PhysicsSystem.cpp, Body.cpp). From #24: kinematic sync still runs once a frame after
  the steps; move it into the step loop (`Physics::GetStepSignal()`). Effort: medium
- #27 Colliders: Polygon2D one shape when convex, convex-merged pieces otherwise; one mass update per collider; new
  `Hull2D` and offset `Box2D` / `Circle2D` (note 20). Effort: high
- #28 PhysicsSystem syncs only moved bodies via `b2World_GetBodyEvents` (note 24, small gain). Effort: medium
- #29 Physics small items: auto entity id, live SetMaterial, AddCollider guard, units/gravity in EngineSettings,
  working DrawColliders, query filter (note 25). Effort: medium
- #30 Mark audit notes 12 and 17A as fixed in `sandcastle_audit/00_README.md` (or delete them). Effort: low
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
