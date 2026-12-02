# SandCastle: to try

Newest first. Only the planner writes this file.

## #24 Physics step rate, physics off
- #24: bench, Release|x64: in `Tests/src/main.cpp`, comment out `Benchmark2();`, add
  `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls);` (now 60 Hz). Compare "per sim-second: box2d X ms" with the
  baseline 203.5 ms: expect about 110-120 ms. Don't compare "engine path" (it moves with fps).
- #24: same-rate check: `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls, 10.f, 0.01f);`: box2d close to 203.5 ms per
  sim-second, like the baseline.
- #24: a game with `settings.physics = false;` starts, runs, and logfile.txt says "Physics off
  (EngineSettings::physics = false)." with no physics errors.
