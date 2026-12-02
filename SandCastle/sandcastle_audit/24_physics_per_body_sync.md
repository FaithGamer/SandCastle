# 24 — PhysicsSystem touches every DynamicBody each step and each frame (small cost; move events fix it)

**Severity:** Physics tier 3 (speed, small). Audit #21, 2026-12-02. girlfriend #4's lead 3: confirmed in the code,
but the measured cost is small next to the step itself.
**Engine:** `C:/dev/SandCastle/SandCastle/`
**Benchmark:** `bench2.exe -sync 1` (tools folder in note 18).

## What's wrong

- `PhysicsSystem::FixedUpdate` (`src/Physics/PhysicsSystem.cpp:71-83`): for every DynamicBody, copies curr to prev,
  calls `b2Body_IsAwake`, and for awake ones `b2Body_GetPosition` + `b2Body_GetRotation` (each an id lookup into the
  world's body array and solver set).
- `PhysicsSystem::Update` (`:43-64`): every frame, for every DynamicBody, lerps and writes the Transform with
  `SetWorldPosition` + `SetWorldRotation`, sleeping bodies included.

Box2D already lists the bodies that moved: `b2World_GetBodyEvents` (`include/box2d/box2d.h:45`, event type
`types.h:1136-1142`: transform, body id, user data, `fellAsleep`).

## Evidence (bench2 -sync 1, 1000 girlfriend objects, Release)

| dt | all-bodies snapshot / step | move events / step | events per step |
|---|---|---|---|
| 0.01 | 0.018 ms | 0.008 ms | 979 |
| 1/60 | 0.016 ms | 0.009 ms | 986 |

At 100 Hz that is 1.8 ms against 0.8 ms per second: about 1% of the step cost (143 ms per second). While the pile
settles nearly every body moves each step, so the event list is almost as long as the body list. The Transform writes
in `Update` aren't in bench2 (they need the engine); girlfriend's profile gives `PhysicsSystem::Update`'s lambda 1.3%
of the main thread's samples (`prof_1000.txt`). Worth doing for scenes where most bodies sleep, not for the pile.

## Proposed fix task

- `FixedUpdate` (or note 18's step loop): after each step, walk `b2World_GetBodyEvents`; the event's `userData` is
  `&Body::userData` (`src/Physics/Body.cpp:53`), stable since Body is a `PointableComponent`
  (`include/SandCastle/Physics/Body.h:49`); store the DynamicBody pointer there instead (or next to the entity id) to
  get from the event to the body. Update prev/curr only for moved bodies and keep them in a "moved" list.
- `Update`: write Transforms only for bodies in the moved list; a body that `fellAsleep` gets one last write with
  prev = curr and leaves the list.
- Keep the all-bodies path for teleports (note 22) and for bodies added this frame.

**Measure:** bench2 `-sync 1` for the sync part; in the engine, PhysicsSystem's Update + fixed time in the Systems
profiler with PhysicsBench's scripted run (note 23), on a settled pile (most bodies asleep) and a falling one.
**Size:** small-medium (~80 lines), engine-source task. Run after notes 18 and 21 (same file).
