# 23 — PhysicsBench only emits one-shape bodies and has no scripted run: it can't measure the real cost

**Severity:** Physics tier 2 (measurement; needed to check notes 18-22 and 24 in the engine path). Audit #21,
2026-12-02. Confirms girlfriend #4's lead 5.
**Engine repo:** `C:/dev/SandCastle/Tests/`
**Status:** done in #23 (2026-12-02): `PhysicsBenchRun(count, shape, seconds, fixedStep, subSteps)` and the
compound shapes (hulls, 6 boxes, polygon2D) in `Tests/src/PhysicsBench.h`; how to run it and read its log is in the
comment at the top of that file.

## What's wrong

`Tests/src/PhysicsBench.h` emits one circle or one centered box per body (`Emit`, lines 208-252, the collider at
`:230-240`). girlfriend's pile cost comes from multi-shape bodies: contacts grow with shapes x shapes per touching pair
(1000 objects: 1,443 hull shapes give 3,070 contacts; 6,103 boxes gave 27,700, bench2). The bench also has no fixed
scenario and no step timing: it is driven by hand from ImGui and shows fps only, so two runs never compare.

Its bucket is three kinematic bodies moved by teleport (note 21).

## Proposed fix task (not done in #21: no engine build allowed here, and bench2 covers Box2D itself)

Keep it small, all in `Tests/src/PhysicsBench.h`:
- Emit shape "compound": bodies made of K convex pieces at offsets. Until note 20's `Hull2D` / offset `Box2D` exist,
  use a bench-local `Collider` subclass like girlfriend's `BurnCollider` (`girlfriend/src/system/BurnSysShared.h:62-84`)
  with 2-4 offset boxes or girlfriend's hulls (`hulls.txt` in the tools folder of note 18, 7 objects, 1-2 hulls each),
  plus a "Polygon2D" option for note 20's before/after.
- A scripted run: a key or ImGui button spawns N bodies (100 / 1000 / 2000) at fixed seeded positions, runs 10 s, and
  logs avg / p95 / peak of PhysicsSystem's time per frame (Systems profiler), physics steps per second, contacts and
  awake bodies at the end, to the log. Same output shape as bench2 so the numbers line up.
- World setup matching girlfriend: `b2SetLengthUnitsPerMeter(32)` before `Engine::Init`, gravity -420,
  `b2World_SetMaximumLinearSpeed(3000)`.

**Measure:** the run itself is the measure; first numbers become the baseline for notes 18, 19, 20, 24.
**Size:** small-medium (~150 lines, one header). Tests only, no engine source. The user builds and runs it
(`Tests` project, uncomment `PhysicsBench()` in `Tests/src/main.cpp:60`), since workers can't link or launch.
