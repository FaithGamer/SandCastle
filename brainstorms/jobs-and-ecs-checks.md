# Brainstorm: the job pool and the dev-build ECS checks (B' and C)

Item #9 (S9 of `sandcastle-project-setup.md`). Done when this note has the API and the S10 task list.
Fixed already (setup Decisions 24-27): B' checks in dev builds only, C one shared pool (`Jobs::Run`,
`Jobs::ParallelFor`, a handle), D an ECS task only reads, A/B'/C only add to the engine; madman compiles unchanged.

## What I read (facts the design rests on)
- madman: 9 systems each own a `WorkerThread` reading the registry; tasks queued in LateUpdate, joined at the top of the
  owner's next FixedUpdate/Update (`Sync*`). `Workers::WaitAll(source_location)` joins all 9; dev builds have a wait
  ledger (ms and "blocks" over 2 us, per call site x per worker; `SetWaitLedger`, `DrainWaits`). Nested helpers:
  ProjectileSys' up to 7 seek helpers, DroneSys' rank helpers, waited inside the task. Non-ECS threads: HordeSys
  fieldWorker, GnomeSys trajectory cook, TelemetrySys sender. Push order in `InitSystems.cpp` is the safety today.
- Engine: `WorkerThread` (one thread, double queue, `Wait()`), used by RenderQueue. `Entity::Create`/`Destroy` are in
  `Entity.cpp` (compiled with the lib's defines); `Add`/`AddGet`/`Remove`/`DestroyAll` are header templates (compiled
  with the game's defines). S8's `checkWarm` uses `_DEBUG`.
- Defines: engine Distrib = `SANDCASTLE_DISTRIB`; madman Distrib = `DISTRIB`, Demo = `DEMO;DISTRIB`, both link the
  engine's x64-Distrib lib. madman Debug/Release define neither. So a header template can't tell Distrib from Release
  through an engine define today.
- This machine: 24 logical cores.

## The API (settled)
```cpp
namespace SandCastle {
    enum class JobKind { Plain, EcsReader };       // EcsReader: reads the registry (rule D: reads only)
    class JobHandle {                              // cheap to copy; default-constructed = already done
    public:
        void Wait(std::source_location at = std::source_location::current()); // helps: runs queued jobs meanwhile
        bool Done() const;
    };
    struct JobWait { const char* file; const char* function; uint32_t line; const char* job; double ms; uint32_t blocks; };
    class Jobs {
    public:
        static JobHandle Run(const char* name, std::function<void()> fn, JobKind kind = JobKind::Plain,
                             std::source_location at = std::source_location::current());
        static JobHandle ParallelFor(const char* name, size_t count, size_t minChunk,
                                     std::function<void(size_t begin, size_t end)> fn,
                                     JobKind kind = JobKind::Plain,
                                     std::source_location at = std::source_location::current());
        static void WaitEcsReaders(std::source_location at = std::source_location::current());
        static int ThreadCount();
        // dev builds only (not in SANDCASTLE_DISTRIB): the wait ledger
        static void SetWaitLedger(bool on);
        static void DrainWaits(std::vector<JobWait>& into);
    };
}
```
Names are string literals (static storage), like madman's source_location strings.

## Decisions
- 2026-12-02. An EcsReader job counts as live from `Run` until it is waited (`handle.Wait()` or
  `Jobs::WaitEcsReaders()`), not until it finishes. The check is deterministic: a missing wait fails every time.
- 2026-12-02. New opt-in define `SC_ECS_CHECKS`. The engine vcxproj sets it in Debug and Release; each game sets it
  in its own Debug and Release (the scaffold does, madman doesn't yet). Header-template checks (Add/AddGet/Remove/
  DestroyAll) are gated by it; Create/Destroy check in the lib (lib Debug/Release). A game that sets it but links the
  Distrib lib gets a link error (the check symbol is missing).
- 2026-12-02. Waiting helps: `JobHandle::Wait` and `WaitEcsReaders` run queued jobs on the waiting thread until
  done. Needed so a job can wait on its own ParallelFor (nested) without deadlocking the shared pool. (madman can't
  deadlock today: its helpers are private threads.)
- 2026-12-02. Off the main thread, `Entity::Create/Destroy/Add/AddGet/Remove/DestroyAll` are an error in dev builds
  (same check, same define): rule D enforced by the engine, not just written.
- 2026-12-02. How it stops: LOG_ERROR naming the mutation's call site AND the live reader (job name + where it was
  run), flush the log, then break into the debugger if one is attached, else abort.
- 2026-12-02. Wait ledger, dev builds: keyed by call site x job name. Both a numbers API like madman's
  (`Jobs::SetWaitLedger`, `Jobs::DrainWaits`) and an ImGui "Jobs" panel (slowest waits first).
- 2026-12-02. Rule D gains one line, for crashes only: while a reader job is live, the main thread must not change
  anything in a component the job reads that can move memory (grow/shrink a container, a string, swap a pointer it
  follows). Plain values (a position, a float) may change: a job seeing them a frame stale or half-updated is
  accepted. Not checked by the engine (too costly).
- 2026-12-02. Pool size: `hardware_concurrency() - 2` (main, render), at least 1, CAPPED at 16 (24 cores here -> 16;
  Steam Deck 8 -> 6). EngineSettings key `job_threads` (0 = auto) overrides it and may go above the cap (testing).
  Why the cap: the user had a 64-core player crash/misbehave in Idle Colony (LoveColonySB) with core-based thread
  counts; a fixed max fixed it. More threads rarely help a frame, and code quietly assumes a max (madman's
  kMaxSeekHelpers). ParallelFor's chunking must not change results with the thread count.
- 2026-12-02. Technical defaults: jobs held in `std::function` (one allocation per job, fine at tens a frame;
  ParallelFor is one job object, not one per index). The pool starts in `Engine::Init` before the game's Init (so
  OnStart can use it) and stops after the systems are removed and before the registry is cleared. `WorkerThread`
  stays unchanged (RenderQueue, madman, long-lived non-ECS threads).
- 2026-12-02. madman's move to the pool: notes only, no task now (the user's call, later).

## Open questions
(none)

## Still to raise
(none)

## madman's move later (notes only, not a task)
One system at a time: `WorkerThread worker` -> a `JobHandle` in its Data; `worker.Queue(&Task)` ->
`Jobs::Run("horde.grid", ..., JobKind::EcsReader)`; `WaitWorker` -> `handle.Wait()`; `Workers::WaitAll` ->
`Jobs::WaitEcsReaders()` plus the joins of the systems not moved yet; seek/rank helpers -> a `ParallelFor` inside the
task. Then madman sets `SC_ECS_CHECKS` in Debug/Release, drops its ledger for the engine's, and the push-order comment
in `InitSystems.cpp` shrinks. Caveat while half moved: the checks only see moved systems. Non-ECS threads (fieldWorker,
gnome cook, telemetry) may stay WorkerThreads.

## Tasks for S10 (engine source, one worker at a time, in this order)

### S10a. The job pool (`Jobs`)
- New `include/SandCastle/Core/Jobs.h` + `src/Core/Jobs.cpp` (in the vcxproj, in `Core.h`), the API above.
- Pool: `min(hardware_concurrency() - 2, 16)`, at least 1; `EngineSettings` key `job_threads` (0 = auto, may exceed
  16). Started in `Engine::Init` before the game's Init; stopped after systems are removed, before the registry is
  cleared.
- Waiting helps (runs queued jobs). Nested `ParallelFor` inside a job must not deadlock with a pool of 1 thread.
- EcsReader jobs counted live from Run until waited (needed by S10b).
- Dev builds (not `SANDCASTLE_DISTRIB`): the wait ledger (call site x job name: ms, blocks over 2 us), `SetWaitLedger`,
  `DrainWaits`, and an ImGui "Jobs" panel (under `SC_IMGUI`), slowest first. Distrib: no ledger code, `at` unused.
- Tests (the root `Tests` project): Run/Wait, ParallelFor covers every index once, nested ParallelFor with 1 thread, the
  cap, WaitEcsReaders waits only readers.
- Docs: `docs/PATTERNS.md` threading section, engine CLAUDE.md (Core module line, cross-cutting table), `docs/MODULES.md`.

### S10b. The dev-build ECS checks (`SC_ECS_CHECKS`)
- After S10a.
- Define `SC_ECS_CHECKS`: engine vcxproj Debug and Release; scaffold's vcxproj Debug and Release; `docs/BUILD.md` and
  the engine CLAUDE.md defines table.
- `Entity::Create/Destroy` (in Entity.cpp, lib Debug/Release) and `Add/AddGet/Remove/DestroyAll` (header, under
  `SC_ECS_CHECKS`, with a `std::source_location` default arg or a macro so the error has the call site; must not
  change any existing call) stop when: not on the main thread, or an EcsReader job is live (not yet waited).
- The error: LOG_ERROR with the mutation's call site and the live reader's name + where it was run, flush, then
  break if a debugger is attached, else abort.
- Zero cost in Distrib/Demo: prove it like S8 (Release-vs-Distrib assembly of a function calling `Add<T>()`; Distrib
  has no added instruction). madman compiles unchanged (compile_check on a few madman files).
- Tests: a mutation while a reader is live and unwaited fails (death test or a test hook instead of abort); after the
  wait it passes; Add from a job fails.
- Rules: `rules/threading.md`: replace rule 6 with "run ECS readers as `JobKind::EcsReader`, call
  `Jobs::WaitEcsReaders()` (or the handle's Wait) before structural changes; dev builds stop if you forget"; keep rule
  7; rule D gains the crash-only line (don't move memory a live reader reads; plain values may be a frame stale).
  Old `WorkerThread` readers: still need rule-6-style manual joins (say so). The games get it through
  `tools/sync_rules.py`.
- Note for girlfriend's planner (a request, not this worker's edit): set `SC_ECS_CHECKS` in girlfriend's Debug and
  Release.
