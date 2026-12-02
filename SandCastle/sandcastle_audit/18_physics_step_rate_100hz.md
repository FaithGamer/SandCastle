# 18 — Physics steps at 100 Hz (not 10 Hz): 1.8x the work of Box2D's recommended 60 Hz

**Severity:** Physics tier 1 (speed; the biggest and cheapest win). Audit #21, 2026-12-02.
**Engine:** `C:/dev/SandCastle/SandCastle/`
**Benchmark:** `bench2.exe` (Box2D only, girlfriend's burn pile), tools folder
`C:/Users/darkc/AppData/Local/Claude-Data/claude_pzs8sxrjxfjjc/side-session-notes/local_6007a652-1334-4567-a4be-84b4d7fb0d51/21-physics-audit/` (its README says how to build and run it).

## What's wrong

girlfriend #4's lead said the fixed step is 0.1 s (10 Hz). It isn't: that is only the value `Time::fixedDelta`
holds before `Engine::Init`. The real step is **0.01 s (100 Hz)**:

- `src/Core/Time.cpp:9`: `Time Time::fixedDelta = 0.1f;` (static start value)
- `src/EngineSettings.cpp:10`: `fixedUpdateTimeStep(0.01f)` (the EngineSettings default)
- `src/Engine.cpp:82`: `Systems::SetFixedUpdateTime(settings.fixedUpdateTimeStep);` overwrites it at init
- girlfriend's `src/main.cpp:15-22` builds a default `EngineSettings` and never sets it, so it runs at 100 Hz.

`PhysicsSystem::FixedUpdate` (`src/Physics/PhysicsSystem.cpp:66-68`) calls `Physics::Step(Time::FixedDelta())` once per
fixed update, with 4 sub-steps (`include/SandCastle/Physics/Physics.h:59`). That is 100 steps x 4 sub-steps = 400
solver passes a second. Box2D v3's recommended setting is 60 Hz with 4 sub-steps.

Box2D's cost per step barely depends on dt, so the cost per second scales with the step rate.

## Evidence (bench2, Release, single thread, 4 sub-steps, 10 s of simulation)

| objects (girlfriend hulls) | dt | avg ms/step | p95 | ms per sim-second |
|---|---|---|---|---|
| 1000 | 0.01 (today) | 1.43 | 2.28 | **143** |
| 1000 | 1/60 | 1.32 | 2.09 | **79** (-45%) |
| 1000 | 1/30 | 1.93 | 3.41 | 58, but nothing sleeps and contacts rise 3,070 -> 3,752 |
| 2000 | 0.01 | 3.72 | 7.47 | 372 |
| 2000 | 1/60 | 3.19 | 6.75 | 192 (-48%) |
| 1000 old boxes (pre girlfriend #4) | 0.01 | 13.7 | 28.0 | 1375: more than real time |

Two more things the numbers show:
- girlfriend #4's table (4.7 ms a step at 1000 objects) was measured at dt 0.1, a step the game never uses. At dt 0.1
  the pile jitters: 10,161 contacts at the end against 3,070 at dt 0.01 for the same 1000 objects. Measure at the real
  step from now on.
- The old boxes needed 1.37 s of physics per second at 100 Hz. `Systems::Update` runs at most 4 fixed steps a frame and
  then drops the rest of the accumulator (`src/ECS/Systems.cpp:23` `m_maxFixedUpdate(3)`, `:143-146`): the
  simulation silently runs in slow motion when a step costs more than ~1/4 of a frame. That is the "hitch" girlfriend
  felt, not a 100 ms beat.

Hitch shape at 100 Hz on a 60 Hz display: frames alternate 1 and 2 physics steps (1.4 / 2.9 ms at 1000 hulls). At
60 Hz it is one step a frame. With the interpolation in PhysicsSystem::Update the visuals stay smooth either way.

## Why the default can't just change in EngineSettings

madman doesn't use physics but runs a lot of gameplay on FixedUpdate (`madman/src/system/AoeSys.cpp:106`,
`BeamSys.cpp:85`, ...) at the default 0.01. Changing `EngineSettings::fixedUpdateTimeStep` changes madman's game
timing: against the two-games rule.

## 30 Hz checked too (after the user suggested it)

Over a longer run the pile settles at 60 Hz but never at 30 Hz, so 30 Hz isn't cheaper (bench2, 1000 hulls, 20 s,
single thread):

| step | avg ms/step | ms per sim-second | awake at the end |
|---|---|---|---|
| 60 Hz, 4 sub-steps | 0.87 | 52 | 527 of 1000 |
| 30 Hz, 4 sub-steps | 1.69 | 51 | 997 |
| 30 Hz, 8 sub-steps | 1.55 | 47 | 1000 |

30 Hz wins only in the first ~10 s (58 against 79 ms per second), while the pile falls. It also adds up to 33 ms of
visual latency through the interpolation (17 ms at 60 Hz).

## Decision (user, 2026-12-02)

Each game sets its own physics rate. The engine gives physics its own step, apart from `Systems`' fixed step. The
engine default stays a proposal (60 Hz, from the numbers above); girlfriend picks its own rate (the user leans to
30 Hz with interpolation; once the setting exists, trying both in the game is cheap).

## Proposed fix task

Give physics its own step rate, decoupled from `Systems`' fixed step, settable by each game, default
**1/60 s, 4 sub-steps**:
- `Physics::SetStepRate(float hz)` / `GetStepRate()` (default 60) in `include/SandCastle/Physics/Physics.h`,
  `src/Physics/Physics.cpp`, callable any time (a game may change it at runtime); `EngineSettings::physicsStepRate`
  and the JSON key `physics_step_hz`, applied by `Engine::Init`. Sub-steps stay `Physics::SetSubStepCount`.
- `PhysicsSystem` (`src/Physics/PhysicsSystem.cpp`) keeps its own accumulator: in `Update` (not FixedUpdate) add
  `Time::Delta()`, run `Physics::Step(1/rate)` while it holds a step (cap the steps per frame like Systems does, and
  log a warning once when the cap drops time), snapshot after each step, interpolate with its own alpha instead of
  `Systems::GetFixedUpdateAlpha()`. Time scale: step with `rate` steps of `(1/rate) * timeScale`, as FixedDelta does.
- Kinematic sync (note 21) moves into that same step loop.
- Docs: `Physics.h` briefs, `docs/MODULES.md` physics part.
- Also set `Time.cpp:9`'s start value to 0.01 so headless use before Engine::Init matches the real default (no game
  depends on the 0.1).

Cheaper alternative, game-side, if the user prefers: girlfriend sets `settings.fixedUpdateTimeStep = 1.f / 60.f` in
its `main.cpp`. That also moves girlfriend's other FixedUpdate systems to 60 Hz, which is girlfriend's call.

**Measure:** bench2 `-n 1000 -dt 0.01` against `-dt 0.016667` (and `-n 2000`): expect about -45% physics ms per
second. In the game: Systems profiler (`fixedMs` of PhysicsSystem per frame, or its Update time after the move), same
1000-object burn pile, before and after.
**Size:** small-medium (one system and one header; ~80 lines), engine-source task.
