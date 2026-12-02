# 20 — Polygon2D cuts every outline into triangles (12x the step cost), and there is no convex or offset collider

**Severity:** Physics tier 1 for any game that uses Polygon2D for moving bodies; an API gap for compound bodies.
Audit #21, 2026-12-02.
**Engine:** `C:/dev/SandCastle/SandCastle/`
**Benchmark:** `bench2.exe -single 4` against `-single 3` (tools folder in note 18).

## What's wrong

1. `Polygon2D::CreateShapes` (`src/Physics/Collider.cpp:257-283`) triangulates the outline with earcut and creates
   one Box2D polygon shape **per triangle**, even when the outline is convex and fits in one Box2D polygon
   (`B2_MAX_POLYGON_VERTICES` = 8). An 8-corner convex outline becomes 6 shapes. Contacts grow with shapes x shapes
   per touching pair, so a pile of them costs an order of magnitude more.
2. Each triangle is created with the default `updateBodyMass = true` (`Collider::SetBody`, `Collider.cpp:142-151`,
   `b2DefaultShapeDef`), so the body's mass is recomputed once per triangle: O(shapes^2) at creation.
3. The engine has no collider for "one convex polygon" and no way to place a collider off the body's center:
   `Box2D(w, h)` is always `b2MakeBox` centered on the body (`Collider.cpp:180-193`), `Circle2D` is centered too. A
   compound body (several boxes or hulls at offsets) can't be built from engine colliders at all. girlfriend had to
   write its own `Collider` subclass for its hulls (`girlfriend/src/system/BurnSysShared.h:62-84`, `BurnCollider`:
   `b2MakePolygon` per hull, `updateBodyMass = false`, one `b2Body_ApplyMassFromShapes`).

## Evidence (bench2, Release, 1000 girlfriend objects, dt 0.01, 4 sub-steps, single thread)

| collider | shapes | avg ms/step | p95 | contacts at end | ms per sim-second |
|---|---|---|---|---|---|
| convex hulls, one Box2D polygon each (`-single 3`) | 1,443 | 1.43 | 2.22 | 3,070 | 143 |
| the same hulls cut into triangles, as Polygon2D does (`-single 4`) | 6,202 | **17.1** | 37.7 | 35,979 | 1,710 |

12x the step cost for the same outlines: more than real time at 100 Hz.

## Proposed fix task

All additive (no existing call changes meaning except Polygon2D's shape count, which only gets smaller):
- `Polygon2D::CreateShapes`: if the outline is convex and has at most 8 points, make one polygon
  (`b2ComputeHull` + `b2MakePolygon`). Otherwise merge earcut's triangles into convex pieces of at most 8 points
  (Hertel-Mehlhorn: drop a shared diagonal when the union stays convex), then one shape per piece.
- Every collider: create its shapes with `updateBodyMass = false`, then one `b2Body_ApplyMassFromShapes` at the end
  of `Collider::SetBody`.
- New `Hull2D` collider (`include/SandCastle/Physics/Collider.h`, `src/Physics/Collider.cpp`): one convex polygon,
  up to 8 points, optional corner radius (`b2MakePolygon(&hull, radius)`); a constructor taking several hulls for a
  compound body (what girlfriend's `BurnCollider` does), so games don't subclass `Collider` for it.
- `Box2D(Vec2f size, Vec2f offset, float angleDegrees)` (`b2MakeOffsetBox`) and `Circle2D(float radius, Vec2f
  offset)`, both additive overloads.
- Debug wireframes (`SetupRender`) follow the offsets.
- Docs: `Collider.h` briefs, `docs/MODULES.md`.

Afterwards girlfriend can drop `BurnCollider` for `Hull2D` (a request to girlfriend, its call).

**Measure:** bench2 `-n 1000 -dt 0.01 -single 4` against `-single 3` gives the ceiling. For the engine path, the
compound mode of PhysicsBench (note 23) with Polygon2D bodies, before and after: shape count and avg ms per step
should drop to the `-single 3` level. Unit check in `Tests/src/PhysicsTest.h`: a convex 6-point Polygon2D makes 1
shape; an L-shaped outline makes 2; mass equals the outline's area x density.
**Size:** medium (~200 lines, mostly the convex merge), engine-source task.
