# 25 — Physics: small API and correctness items (entity id by hand, live materials, units, dead debug draw...)

**Status:** fixed by #29, 25G by #34; 25D documented. Details under each item.

**Severity:** Physics tier 3 (none is urgent; each is a footgun or dead code). Audit #21, 2026-12-02.
**Engine:** `C:/dev/SandCastle/SandCastle/`

Independent small items. Do them together, or pick.

---

## 25A — Every game must set `body->userData.entityId` by hand, and the default is a real entity

**Fixed (#29):** `on_construct` hooks for the three body types, connected in `Physics`'s constructor (`src/Physics/Physics.cpp`, `HookBodyEntity`); move assignment keeps the body's entity when it is on one (a body off the ECS takes the other's, as before). Manual writes still work. The default stays `EntityId(0)` for bodies outside the ECS (changing it could change what a game compares against).

Queries report `Collider::UserData::entityId` (`src/Physics/Physics.cpp:52-66`, `MakeRaycastResult`, and the overlap
callbacks). Nothing in the engine sets it: `Body::CreateB2Body` only points Box2D at `&userData`
(`src/Physics/Body.cpp:47-55`). Every caller writes it after `AddGet` (girlfriend `BurnSys.cpp:369`,
`SandboxSys.cpp:116`; `Tests/src/PhysicsBench.h:189`, `:228`; `PhysicsPlayground.h` x5). Forget it and every hit
reports `EntityId(0)` (`include/SandCastle/Physics/Collider.h:61`), which is a valid EnTT entity (the first one made).

**Fix:** set it automatically: registry `on_construct` hooks for `StaticBody`, `KinematicBody`, `DynamicBody`
(connected once, in `PhysicsSystem`'s constructor or `Engine::Init`) write `userData.entityId`. Keep the field
public so existing manual writes stay harmless. **Size:** small.

## 25B — `Collider::SetMaterial` is ignored once the collider is attached

**Fixed (#29):** `SetMaterial` after `AddCollider` sets density (one `b2Body_ApplyMassFromShapes`), friction and restitution on the live shapes.

`src/Physics/Collider.cpp:130-140` logs a warning and returns when shapes exist (documented in `Collider.h:65-68`).
Box2D 3.1 can change these live: `b2Shape_SetDensity(id, d, false)` + one `b2Body_ApplyMassFromShapes`,
`b2Shape_SetFriction`, `b2Shape_SetRestitution` (`include/box2d/box2d.h:530-545`).

**Fix:** apply to existing shapes, update the brief. **Size:** small.

## 25C — `AddCollider` accepts a collider already attached to another body

**Fixed (#29):** `AddCollider` refuses (`LOG_ERROR`) a collider already on a body, this one or another, and a null one.

`Body::AddCollider` (`Body.cpp:107-117`) -> `Collider::SetBody` (`Collider.cpp:142-151`) overwrites `m_body` and
appends the new body's shapes to `m_shapes`, which still hold the first body's shapes. `ClearCollider` on either body
then destroys both bodies' shapes.

**Fix:** `LOG_ERROR` and return when `collider->GetBody()` is set (or build a copy). **Size:** tiny.

## 25D — A DynamicBody left without shapes has mass 0

**Documented (#29):** Box2D 3.1 gives a dynamic body of mass 0 no gravity (`solver.c:99`, gravity scale 0 when `invMass` is 0): it hangs. Said in `Body::ClearCollider`'s brief; no minimum mass (girlfriend can destroy the entity).

`ClearCollider` (`Body.cpp:119-131`) ends with `b2Body_ApplyMassFromShapes`; with no shapes left the mass is 0
(probe.exe: `mass of shapeless body after ApplyMassFromShapes = 0.000`). girlfriend can hit this when an object burns
to nothing (`BurnSysShape.cpp:140-147` skips AddCollider when no hull is left). Check how Box2D 3.1 integrates a
dynamic body of mass 0 (probably no gravity: it would hang where it is) and either document "destroy the entity" or
give it a minimum mass.

**Size:** tiny (doc) to small.

## 25E — World units: hard-coded gravity, length units only through a raw Box2D call

**Fixed (#29):** `EngineSettings::physicsUnitsPerMeter` / `physicsGravity` / `physicsMaxSpeed` / `physicsSleepThreshold` (JSON `physics_units_per_meter`, `physics_gravity`, `physics_max_speed`, `physics_sleep_threshold`), applied in `Engine::Init` (units before the world is made). Unset = unchanged (Box2D's 1 unit a meter or the game's own `b2SetLengthUnitsPerMeter`, gravity {0, -9.81}). `Physics::SetLengthUnitsPerMeter` (remakes the empty world), `SetMaximumSpeed`, `SetDefaultSleepThreshold`; `DynamicBody::SetSleepThreshold` (from #33).

`Physics::Physics` sets gravity `{0, -9.81}` (`src/Physics/Physics.cpp:30`) whatever the game's units are. A
pixel-unit game must call `b2SetLengthUnitsPerMeter` itself before `Engine::Init` (girlfriend `src/main.cpp:21`,
"Must be set before the world exists"), and `b2World_SetMaximumLinearSpeed` on the raw world
(`SandboxSys.cpp:107`). Nothing in the engine says so.

**Fix:** `EngineSettings` keys `physics_units_per_meter`, `physics_gravity` (and the step rate / workers of notes 18
and 19), applied in `Engine::Init` before `Physics::Instance()`; `Physics::SetMaximumSpeed`. Defaults unchanged
(units 1, gravity -9.81) so nothing changes for a game that doesn't set them. **Size:** small.

## 25F — `Physics::DrawColliders(true)` does nothing

**Fixed (#29):** `ColliderRenderDebugSystem` runs `b2World_Draw` each frame and pushes each line as a thin quad (Renderer2D's white texture) on the DebugLayer: WireRender/LineRenderer are dormant, quads are the draw path that works. Box2D's options (bounds, contacts...) through `GetOptions()`.

It pushes `ColliderRenderDebugSystem` (`Physics.cpp:317-327`), whose `UpdateQueue` body is a comment: "Collider
render entity creation is currently disabled" (`src/Physics/ColliderRenderDebugSystem.cpp:41-45`). The colliders'
`SetupRender` wireframes are never shown.

**Fix:** draw the shapes straight from Box2D (`b2World_Draw` with a `b2DebugDraw` that feeds `LineRenderer` /
WireRender on the DebugLayer), which also shows contacts and AABBs and needs no entity per collider; or remove the call
and say so. **Size:** small-medium. Useful while tuning the pile.

## 25G — The Box2D world is never destroyed

**Fixed (#34):** `Engine::Launch`'s shutdown calls `Physics::Kill()` right after `Jobs::Stop()` (no step, no Box2D task left), and `~Physics` destroys the world once (none when physics is off). The registry isn't cleared by the engine: it goes at static exit, after; Box2D wipes a destroyed world's bodies, so `b2Body_IsValid` is false and Body destructors skip `b2DestroyBody`.

`Engine::Launch`'s shutdown (`src/Engine.cpp:141-149`) kills Inputs, Systems, Ui, Renderer2D, Window, but not
Physics: `b2DestroyWorld` (`Physics.cpp:33-36`) never runs. Harmless at exit today. If it is added, it must come after
the registry is cleared (Body destructors call `b2DestroyBody`, guarded by `b2Body_IsValid`). **Size:** tiny.

## 25H — Queries hand every shape to the callback, and de-duplicate in O(hits^2)

**Fixed (#29):** the mask goes to Box2D's query filter; one-shape bodies skip de-duplication, the others use a hash set. Measured (Box2D-only `qbench.exe`, side-session notes `29-query-filter/`): 1000 CircleOverlap of 100 px over the settled pile (515 bodies), all layers 16.4 -> 15.6 ms, a mask matching half the bodies 14.7 -> 8.4 ms, same results. Box2D 3.1 already skipped shapes whose own mask is 0 with the old filter, so nothing reported before is lost.

`QueryAll()` (`Physics.cpp:11-14`) opens Box2D's query filter wide; the layer test runs in each callback.
`AlreadyReported` (`Physics.cpp:111-120`) scans a vector for every hit. A big `CircleOverlap` over a pile of 1000
bodies is ~500k compares. girlfriend calls `Physics::PointInside` per burn cell (`BurnSysSim.cpp:147`).

**Fix:** pass `b2QueryFilter{ UINT64_MAX, mask.flags }` (`include/box2d/types.h:291-299`) so Box2D culls the shapes
whose category shares no bit with the mask (then keep the exact `Contains` test, which is stricter; check Box2D 3.1
also tests the shape's own maskBits against the query's categoryBits, hence UINT64_MAX), and de-duplicate with a small hash set or by sorting ids at the end.
**Measure:** time 1000 `CircleOverlap` calls of radius 100 px over bench2's settled pile (add to bench2 or to
PhysicsBench). **Size:** small.

---

## Stale notes this audit found

- **12 (Body move double free):** written for Box2D v2 (`b2Fixture`, `GetWorld()->DestroyBody`). Fixed by the v3
  port: Body is a `PointableComponent` (`include/SandCastle/Physics/Body.h:49`, EnTT never relocates it), and
  `Body::MoveFrom` nulls the source id and re-points Box2D's user data and the colliders (`src/Physics/Body.cpp:67-87`);
  the destructor checks `b2Body_IsValid` (`Body.cpp:36-45`).
- **17A (Polygon2D AABB sentinels):** fixed: `Collider::GetAABB` starts from the first shape and unions the rest
  (`src/Physics/Collider.cpp:116-128`).
