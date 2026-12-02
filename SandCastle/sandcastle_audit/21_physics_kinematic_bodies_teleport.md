# 21 — KinematicBody is moved by teleport: zero velocity, carries nothing, lets sleeping bodies float

**Severity:** Physics tier 2 (correctness: moving platforms, rotating containers, doors). Audit #21, 2026-12-02.
**Engine:** `C:/dev/SandCastle/SandCastle/`
**Probe:** `probe.exe` (tools folder in note 18).

## What's wrong

`PhysicsSystem::Update` (`src/Physics/PhysicsSystem.cpp:31-36`) syncs every KinematicBody from its Transform each
render frame through `Body::UpdateTransform`, which calls `b2Body_SetTransform` (`src/Physics/Body.cpp:138-154`, the
call at `:153`). Box2D documents that call as a teleport (`include/box2d/box2d.h:246-250`) and has a dedicated call
for kinematic bodies, `b2Body_SetTargetTransform(body, target, timeStep)` (`box2d.h:276-280`): it sets the velocity
that reaches the target in one step and wakes the body.

With a teleport the kinematic body's velocity stays 0, so:
- the solver sees no motion: friction never drags what rests on it, and pushing happens only through overlap
  recovery (`maxContactPushSpeed`, 3 m/s by default), so fast walls tunnel through small bodies;
- a sleeping body resting on it doesn't wake when the platform moves away: it floats;
- the sync runs at the render rate, while the world steps on the fixed rate: several teleports can land between two
  steps (only the last counts) or none.

PhysicsBench's bucket (`Tests/src/PhysicsBench.h:186-204`, rotated with A/D) is moved exactly this way.

## Evidence (probe.exe, Box2D 3.1 Release, 60 Hz, 4 sub-steps)

A 1x1 box rests on a 6-wide kinematic platform; the platform moves 3 units right over 1 s:

| platform moved with | platform velocity | box moved | box asleep afterwards |
|---|---|---|---|
| `b2Body_SetTransform` each step (engine today) | 0.00 | **0.00** (the platform slid out from under it) | yes, even though woken first |
| `b2Body_SetTargetTransform(t, 1/60)` each step | 3.00 | 0.40, carried by friction until it reached the edge | no |

## Proposed fix task

- `PhysicsSystem`: sync kinematic bodies once per physics step, just before `Physics::Step` (in the step loop of
  note 18, or in `FixedUpdate` until then), with `b2Body_SetTargetTransform(id, {pos, rot}, stepDt)` when the target
  differs from the current transform. Keep `Body::UpdateTransform`'s teleport for the first placement and for an
  explicit `KinematicBody::Teleport(pos, rot)` (new, additive) when a game really wants a jump.
- Rotation: the target rotation comes from the Transform in degrees (`Math::Radians`, CCW like the renderer).
- `include/SandCastle/Physics/Body.h:132-139`: update the KinematicBody brief (it follows the Transform with a real
  velocity, one physics step behind).
- Tests: `Tests/src/PhysicsTest.h` case: a dynamic box on a kinematic platform moved through its Transform rides
  along (x moves at least half the platform's distance in 1 s).

**Measure:** probe.exe rows above (teleport 0.00 against target transform carrying). In-engine: PhysicsBench, fill the
bucket, rotate it with A/D: today the bucket slides under the pile and small bodies pass through the walls; after,
the pile turns with it.
**Size:** small (~40 lines), engine-source task. Touches PhysicsSystem.cpp like notes 18, 22 and 24: run them one at a
time.
