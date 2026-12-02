# 22 — Teleporting a sleeping DynamicBody leaves it asleep: it hangs in the air

**Severity:** Physics tier 2 (correctness). Audit #21, 2026-12-02.
**Engine:** `C:/dev/SandCastle/SandCastle/`
**Probe:** `probe.exe` (tools folder in note 18).

## What's wrong

`DynamicBody::UpdateTransform` (`src/Physics/Body.cpp:237-245`) calls `Body::UpdateTransform`, which calls
`b2Body_SetTransform` (`Body.cpp:153`), then snaps the interpolation snapshots. Box2D 3.1's `b2Body_SetTransform`
does not wake a sleeping body and doesn't produce a move event. A game that teleports a resting object (respawn,
"pick up and drop", undo) sees it freeze at the new spot, mid-air, until something touches it.

Side effects with the current PhysicsSystem: `FixedUpdate` only refreshes `m_currPosition` for awake bodies
(`src/Physics/PhysicsSystem.cpp:71-83`). `DynamicBody::UpdateTransform` refreshes the snapshot itself, so its path is
fine; a game that calls `b2Body_SetTransform` on `GetB2Body()` directly gets its sprite snapped back to the old spot
every frame, since `Update` writes the stale snapshot to the Transform (`PhysicsSystem.cpp:43-64`).

## Evidence (probe.exe)

A box asleep on the ground, `b2Body_SetTransform` to y = 8, one step:
`SetTransform on sleeping body: awake after = 0` / `next step: move event for it = 0, y = 8.00 (8 = still floating)`.

Also checked for lead 4 (no bug there): `b2DestroyShape` wakes the bodies touching it (`after b2DestroyShape: lower
awake 1 upper awake 1`), so `Body::ClearCollider` already wakes what rests on it; girlfriend's `WakeContacts`
(`girlfriend/src/system/BurnSysShape.cpp:139`, `:422-438`) is redundant there. Rebuilding colliders gives the right
mass and center (2 boxes: mass 2.000, center x 0.500).

## Proposed fix task

- `DynamicBody::UpdateTransform`: `b2Body_SetAwake(m_bodyId, true)` after the teleport (the other DynamicBody
  setters already wake: `Body.cpp:247-283`). Add a `bool keepVelocity = true` overload only if a game asks.
- `DynamicBody` brief (`include/SandCastle/Physics/Body.h:140-146`): say teleports wake the body and that
  `b2Body_SetTransform` on `GetB2Body()` bypasses the interpolation (use UpdateTransform).
- Tests: `Tests/src/PhysicsTest.h`: settle a box, teleport it up, step 1 s, it fell.

**Measure:** probe.exe's first lines (awake after = 1, y below 8 after the step). Not a speed item.
**Size:** small (a few lines), engine-source task; touches Body.cpp (one at a time with notes 20, 21, 25).
