# SandCastle: to try

Newest first. Only the planner writes this file.

## #28 Sync only moved bodies
- #28: `PhysicsTest();` only (Tests, Debug|x64): expect "--Physics tests: 123 passed, 0 failed--" (last section
  "PhysicsSystem writes only the bodies that moved").
- #28: bench, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls, 30.f);` (30 s shows it more): compare
  "interpolation-only frames ... ms/frame" and "per sim-second at 60 fps: engine path" with #25's 91.7 ms; box2d
  should not change (~71 ms); the gain grows as "end: awake=" falls.

## #26 Physics teleports
- #26: `PhysicsBench();` fill the bucket, rotate it with A/D: the pile turns with the bucket, and small shapes no
  longer pass through the walls.
- #26: `PhysicsPlayground`: the mouse-driven kinematic player shoves dynamic shapes with real speed.

## #25 Box2D on the Jobs pool (and #31's bench rows)
- #25: Tests, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls);`: compare "per sim-second: box2d X ms"
  with 109.0 ms (60 Hz, before #25); note 19 predicts about 45-65 ms with 4 workers. Then `settings.physicsWorkers`
  = 1 (about 109 ms again), 2, 4, 8 in the Tests' EngineSettings (or JSON "physics_workers"); the log line "Physics
  workers: N." shows the count. #31: the log also shows "per sim-second at 60 fps: engine path Z ms", which should
  stay about the same between runs.
- #25: deadlock check: the same run with `settings.jobThreads = 1` (physics workers default to 2), and with
  `jobThreads = 1, physicsWorkers = 8`: it must not freeze.

