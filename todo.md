# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
- #22 ECS check message: hint at OnImGui when no reader is live (from #20)
  `SandCastle/src/ECS/EcsChecks.cpp`'s off-main-thread message (~line 110) only talks about ECS jobs; when no reader is
  live, add that OnImGui runs on the render thread (queue the change for Update). Engine source. Effort: low
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
- #23 PhysicsBench: compound-body emit mode and a scripted, logged run (note 23; Tests only, the user builds and
  runs it). Effort: medium
- #24 Physics step rate per game, and physics can be turned off (note 18; the user's answers in #21)
  Each game sets its own physics rate: `Physics::SetStepRate` (runtime too), EngineSettings `physicsStepRate` / JSON
  `physics_step_hz`; engine default 60 Hz, decoupled from Systems' fixed step so madman is untouched. The user:
  "games should be able to set their own settings for physics rate". Also: `EngineSettings::physics` (JSON
  `physics`, default true): when false, no Box2D world (`src/Engine.cpp:75`), no PhysicsSystem (`:92`), no physics
  workers; `Physics::` calls log an error once instead of crashing. Done when madman can run with physics off and
  girlfriend is unchanged. Effort: medium
- #25 Box2D world on the Jobs pool: workerCount / enqueueTask / finishTask, a `Jobs::WorkerIndex()` (note 19).
  Physics threads settable per project (the user's words): EngineSettings `physicsWorkers` / JSON `physics_workers`,
  default min(4, Jobs threads + 1). Effort: high
- #26 Teleports: kinematic bodies follow with `b2Body_SetTargetTransform` once per physics step; DynamicBody teleport
  wakes the body (notes 21, 22; PhysicsSystem.cpp, Body.cpp). Effort: medium
- #27 Colliders: Polygon2D one shape when convex, convex-merged pieces otherwise; one mass update per collider; new
  `Hull2D` and offset `Box2D` / `Circle2D` (note 20). Effort: high
- #28 PhysicsSystem syncs only moved bodies via `b2World_GetBodyEvents` (note 24, small gain). Effort: medium
- #29 Physics small items: auto entity id, live SetMaterial, AddCollider guard, units/gravity in EngineSettings,
  working DrawColliders, query filter (note 25). Effort: medium
- #30 Mark audit notes 12 and 17A as fixed in `sandcastle_audit/00_README.md` (or delete them). Effort: low
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
