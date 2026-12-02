# SandCastle: to try

Newest first. Only the planner writes this file.

## #27 Colliders
- #27: `PhysicsTest();` only, Debug build: the log ends "--Physics tests: N passed, 0 failed--" (new: shape counts
  convex 1, L 2, U 3, 12-gon 2; masses; Hull2D; offset boxes and circles).
- #27: bench Polygon2D, Release, `PhysicsBenchRun(1000, PhysicsBenchShape::Polygon2D);`: now shapes=1443 and box2d
  per sim-second close to Hulls (83.2 ms). Before: check out c0b78ed, same line: about 6,200 shapes and roughly 10x
  the box2d ms. Then back to main.
- #27: same bench with `PhysicsBenchShape::Hull2D`: should match `Hulls` (1443 shapes, ~83 ms).

## #26 Physics teleports
- #26: `PhysicsBench();` fill the bucket, rotate it with A/D: the pile turns with the bucket, and small shapes no
  longer pass through the walls.
- #26: `PhysicsPlayground`: the mouse-driven kinematic player shoves dynamic shapes with real speed.

## #25 Box2D on the Jobs pool (and #31's bench rows)
- #25: Tests, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls);`: compare "per sim-second: box2d X ms"
  with 109.0 ms (60 Hz, before #25); note 19 predicts about 45-65 ms with 4 workers. Then `settings.physicsWorkers`
  = 1 (about 109 ms again), 2, 8 (4 done: 83.2 ms) in the Tests' EngineSettings (or JSON "physics_workers"); the log line "Physics
  workers: N." shows the count. #31: the log also shows "per sim-second at 60 fps: engine path Z ms", which should
  stay about the same between runs.
- #25: deadlock check: the same run with `settings.jobThreads = 1` (physics workers default to 2), and with
  `jobThreads = 1, physicsWorkers = 8`: it must not freeze.

