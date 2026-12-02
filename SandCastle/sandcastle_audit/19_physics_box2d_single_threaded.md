# 19 — Box2D runs single-threaded although the engine has a 16-thread job pool

**Severity:** Physics tier 1 (speed). Audit #21, 2026-12-02. Confirms girlfriend #4's lead 1, with a smaller gain
than hoped: about 1.6-1.8x, best at 4 workers.
**Engine:** `C:/dev/SandCastle/SandCastle/`
**Benchmark:** `bench2.exe -threads N` (tools folder in note 18).

## What's wrong

`src/Physics/Physics.cpp:27-32`:
```cpp
Physics::Physics()
{
    b2WorldDef def = b2DefaultWorldDef();
    def.gravity = b2Vec2{ 0, -9.81f };
    m_world = b2CreateWorld(&def);
}
```
No `workerCount`, `enqueueTask`, `finishTask`, `userTaskContext` (`include/box2d/types.h:123-136`), so
`b2World_Step` runs every stage on the main thread. girlfriend's profile (`prof_1000.txt` in girlfriend #4's tools)
shows it: ~46% of the main thread in `b2World_Step`, all of it through `b2DefaultAddTaskFcn` (the serial fallback),
while the 16 `Jobs` pool threads sit in `Cnd_wait`.

The world is created by `Engine::Init` (`src/Engine.cpp:75`, `Physics::Instance()`), after `Jobs::Start`
(`src/Engine.cpp:55`), so the pool exists when the world is made. The task callbacks must be set at creation.

## Evidence (bench2, Release, girlfriend hulls, 4 sub-steps, 10 s)

The bench's pool is built like `Jobs` (condition-variable tickets, the waiting thread helps run chunks; main = worker
0), so it should predict what a `Jobs`-backed version gets.

| objects | dt | 1 thread | 2 | 4 | 8 | 16 |
|---|---|---|---|---|---|---|
| 1000 | 0.01 | 1.43 ms | | **0.82** | 1.08 | |
| 1000 | 1/60 | 1.32 | | **0.77** | 1.03 | |
| 1000 | 0.1 | 4.23 | 3.10 | **2.59** | 2.86 | 3.26 |
| 2000 | 0.01 | 3.72 | 2.78 | 2.32 | 2.23 (6 thr) | |
| 2000 | 1/60 | 3.19 | | **1.88** | | |
| 4000 | 1/60 | 8.52 | | **5.27** | | |

With note 18 (60 Hz) and 4 workers: 1000 objects go from 143 to 46 ms of physics per second (3.1x).

Why not more: the pile is one big island and one constraint graph; parts of the step stay serial in Box2D 3.1
(`b2SolveOverflowContacts` 7.9% and `b2SplitIsland` 5.3% exclusive in girlfriend's profile), and with small steps
(~1 ms) the wake-up cost of a condition-variable pool eats the gain past 4 workers.

## Constraints a fix must respect

- Box2D's `b2TaskCallback` gets a `workerIndex` that must be unique among callbacks running at once and in
  `[0, workerCount)` (`types.h:17-33`). `Jobs` has no thread index today (`include/SandCastle/Core/Jobs.h`): the
  fix needs one (`Jobs::WorkerIndex()`, thread_local, 0 on the main thread, 1..N on pool threads) or must map the
  pool's threads itself.
- The solver stage enqueues one task per worker and those tasks spin-wait on each other. A pool that runs a task's
  chunks inline in `Wait` (Jobs does) is fine as long as worker 0's task can always run: bench2's pool has the same
  design and ran every configuration above without a stall. Keep the test on several worker counts.
- `Jobs::ParallelFor` allocates a `shared_ptr` and a `std::function` per call. Box2D enqueues ~10-20 tasks a step; a
  few hundred allocations a second is fine.
- If other `Jobs` are long-running during `FixedUpdate`, the physics tasks queue behind them and Box2D falls back to
  the main thread doing the work: correct, just no speedup.

## Proposed fix task

- `src/Physics/Physics.cpp`: set `def.workerCount`, `def.enqueueTask`, `def.finishTask` (a ParallelFor over
  `[0, itemCount)` with chunk `max(minRange, itemCount / workerCount)`, the task callback called with the running
  thread's worker index; finish = `JobHandle::Wait`). Return `nullptr` from enqueue and run inline when
  `itemCount <= minRange` (Box2D allows it, saves a ticket).
- `include/SandCastle/Core/Jobs.h` / `src/Core/Jobs.cpp`: add `static int WorkerIndex()` (0 = main or any non-pool
  thread, 1..ThreadCount on pool threads). Additive.
- `Physics::SetWorkerCount(int)` / EngineSettings key `physics_workers`, default `min(4, Jobs::ThreadCount() + 1)`;
  must be set before the world exists, or recreate the world (only when it has no bodies).
- Docs: `Physics.h`, `docs/PATTERNS.md#job-pool` (physics uses the pool during FixedUpdate).

**Measure:** bench2 `-n 1000 -dt 0.016667 -threads 1/4/8` before (it is the "after" model); in the game, the Systems
profiler time of PhysicsSystem with the same 1000-object pile, workers 1 against 4, and the Jobs ImGui window's wait
ledger (the finish waits).
**Size:** medium (~120 lines, Physics.cpp + a small Jobs addition), engine-source task. Run after note 18.
