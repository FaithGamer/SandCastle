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

## Why the bench pile never slept (#33, 2026-12-02)

After the fix (#28), `PhysicsBenchRun(1000, Hulls)` still ended on `awake=1000`, so the saving couldn't show. Measured
with a Box2D-only probe of the bench's exact scene (`sleep.exe`, side-session notes folder `33-pile-sleep/`), 60 Hz,
4 sub-steps, `awake` every 2 s:

| run | result |
|---|---|
| the bench as it was (1000, all at once, overlapping) | ~530 bodies leave the sandbox and fall forever at the 3000 px/s cap: awake 1000 at 60 s |
| the same, no overlap (grid) or dropped in at 100/s | still ~470 leave: the sandbox holds about half of 1000 objects |
| the bench, bodies below y -400 destroyed | the ~470 left are **all asleep at 7.4 s** |
| 400 bodies | the pile sleeps by 8 s; only the 51 that escaped stay awake |
| all 1000 kept (walls 1400 px tall), any spawn | never all asleep in 40 s: one island, 25-80 bodies still creeping at 2-50 px/s |
| the same, 8 sub-steps | most bodies under 0.1 px/s, but a few creepers keep the island awake at 40 s |
| the same, sleep threshold 10 px/s | all asleep at 38.6 s |

**Causes, in order:**
1. **The bench (fixed):** the sandbox (walls end at y 180, spawns go to y 320) overflows. The bodies that spill over
   fall forever, awake. `PhysicsBenchRun` now destroys bodies below y -400 and logs `awake=` every 2 s.
2. **A deep pile settles slowly (Box2D, not the engine):** Box2D sleeps a whole island or nothing
   (`solver.c:660`: any body slow for less than 0.5 s keeps its island awake, and the sleep speed includes the contact
   position correction, `solver.c:591-596`). A pile ~14 bodies deep is one island, and under its own weight a few
   bodies keep being nudged. Spawning without overlap doesn't change it.

**Not the cause:**
- **Units:** `b2DefaultBodyDef` sets `sleepThreshold = 0.05 * b2_lengthUnitsPerMeter` (`types.c:34`). With
  `b2SetLengthUnitsPerMeter(32)` before the world is made (girlfriend, the bench), that's already 1.6 px/s
  (Body uses `b2DefaultBodyDef`).
- **The engine:** `PhysicsSystem` never writes to dynamic bodies, and the bench has no kinematic bodies.

For a game with deep piles (girlfriend), the levers are a higher per-body sleep threshold
(`b2Body_SetSleepThreshold`; the engine has no wrapper yet) or more sub-steps (slower).
