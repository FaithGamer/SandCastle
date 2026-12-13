# Patterns

Conventions and runtime patterns common across the engine. Read once before extending the engine; cross-link from this file when in doubt.

## Init order

`Engine::Init` boots subsystems in this exact order ([src/Engine.cpp](../src/Engine.cpp)):

```
Log
├─ Jobs::Start           ← the job pool (EngineSettings job_threads)
└─ Window (SDL3 window + GL contexts)
   └─ Renderer2D::Init        ← spawns the render thread, makes its GL context current
      ├─ LoadingScreen::Begin ← locks the window's size, first frame of the startup loading bar
      └─ Audio::Init
         └─ Assets::Init      ← scans asset folder, compiles shaders, loads textures/anims/textuals;
            │                   reports progress to the loading bar (at most every 16 ms, a report
            │                   pumps the window's events and draws a frame)
            ├─ LoadingScreen::Complete  ← full bar on screen, window size unlocked
            ├─ Audio::PostAssetInit
            ├─ Renderer2D::PostAssetInit  ← picks up default shaders/materials
            ├─ Renderer2D::AddLayer("DebugLayer")
            ├─ Physics        ← Box2D world + step rate (EngineSettings physics_step_hz)
            │                   + Box2D workers on the job pool (physics_workers);
            │                   units (physics_units_per_meter, before the world is made),
            │                   gravity, speed cap, sleep threshold when set;
            │                   skipped when EngineSettings physics is false (no world)
            ├─ Inputs
            ├─ Ui
            ├─ Systems::Init
            ├─ ImGuiLoader (when SC_IMGUI)
            └─ default ECS systems pushed:
               SpriteRenderSystem, LineRendererSystem, WireRenderSystem,
               AnimationSystem, PhysicsSystem (only with physics on), ParticleSystem, States
```

Physics doesn't step on `FixedUpdate`: the `PhysicsSystem` steps the world in its `Update`, at
`Physics::GetStepRate()` (default 60 Hz), on its own accumulator, and interpolates the rendered Transforms
between the last two steps. `Systems`' fixed step (`fixed_time_step`, default 100 Hz) only drives the game's
`FixedUpdate` systems: changing one doesn't change the other. Per-step code (forces, contact events) listens to
`Physics::GetStepSignal()`.

Only moved bodies are synced: after each step the `PhysicsSystem` reads Box2D's body move events
(`b2World_GetBodyEvents`, the awake bodies), snapshots those `DynamicBody`s and keeps them in a list; each frame it
writes only the listed bodies' Transforms. A body that stops (falls asleep) gets one last write at its rest state and
leaves the list, so a sleeping pile costs nothing per step or frame. A `DynamicBody` added to an entity (before or
after the system exists: an EnTT `on_construct` hook, plus a scan when the system is made) and one teleported with
`UpdateTransform` get one write on the next frame, even with no step. So a sleeping body's Transform is no longer
rewritten every frame: moving it by hand (not through `UpdateTransform`) stays until the body moves again. A
`DynamicBody` not in the ECS (held by hand, as headless tests do) isn't tracked. `PhysicsSystem::Advance(frameTime)`
runs one frame with a given time (tests); `GetSyncedCount()` is how many bodies the last frame wrote.

Bodies and teleports: before each step, every `KinematicBody` follows its Transform with a real velocity
(`b2Body_SetTargetTransform`, the frame's motion spread over the frame's steps), so platforms carry what rests on
them, push what they hit and wake what they leave; its first sync, a sync at time scale 0 and
`KinematicBody::UpdateTransform` are teleports. `DynamicBody::UpdateTransform` is a teleport that wakes the body
(Box2D's own teleport doesn't: a sleeping body would hang at its new place); don't call `b2Body_SetTransform` on
`GetB2Body()`, it skips the wake and the interpolation reset.

Colliders and cost: a body's colliders are in its local frame; several on one Body (offset `Box2D` and `Circle2D`,
`Hull2D` with several hulls) make a compound body. Contacts grow with shapes x shapes per touching pair, so a pile
costs by its shape count: a convex outline is one Box2D shape (`Hull2D`, or a convex `Polygon2D`), a concave
`Polygon2D` a few convex pieces of up to 8 corners (triangles merged back, not one shape per triangle), and each
collider updates the body's mass once. `Collider::GetShapeCount()` says what one made.

Then `Engine::Launch()` calls `Entity::WarmAll()` (every component storage, see [Threading](#threading)) and runs `Systems::Update()` until `Engine::Stop()`. The first `Update` closes the loading bar right after `IntegratePending` has started the systems pushed during init, before it polls any event (`LoadingScreen::End`, which drops the input given while loading and holds back the keys still held). Shutdown order:

```
Renderer2D::Wait()      ← drain the render thread
Inputs::Kill
Jobs::WaitEcsReaders    ← no reader left live while the systems tear down
Systems::Kill
Jobs::Stop              ← runs what is still queued, joins the pool (systems may wait jobs in their destructors)
Physics::Kill           ← destroys the Box2D world (none when physics is off); Bodies left on entities go with the registry, later, and skip Box2D (their ids are stale)
Ui::Kill
Renderer2D::Kill
Window::Kill
ImGuiLoader::ExitImGui  (when SC_IMGUI)
```

Implications:
- Push your client systems via `Systems::Push<T>()` **before** `Engine::Init` to land before the engine defaults; push **after** to land after them. Most game logic is fine after.
- Don't reference `Assets::Get<T>` from a static initialiser — Assets is empty until `Init`.
- Don't use `Renderer2D::Get*` (default materials, etc.) from `Renderer2D::Init`-time code — those exist only after `PostAssetInit`.

## Singletons

Pattern: CRTP `Singleton<T>` ([Internal/Singleton.h](../include/SandCastle/Internal/Singleton.h)). `T::Instance()` lazily constructs. Engine destroys via `T::Kill()` during shutdown — never call `Kill()` from game code.

Engine singletons: `Log`, `Assets`, `Window`, `Renderer2D`, `Audio`, `Physics`, `Inputs`, `Ui`, `Systems`. Plus the static `Engine` class itself.

`sys(T)` macro from [Core/Fancy.h](../include/SandCastle/Core/Fancy.h) expands to `Systems::Get<T>()` — but only when client code defines `SC_FANCY`. The engine itself never uses it.

## ECS

EnTT registry under `Entity::registry` (one global). Every component type the code reaches through an `Entity` template is listed at program start, and `Engine::Launch()` creates all their storages before the first frame (see [Threading](#threading)). Components are plain structs — engine ones live in their owning module's headers (`SpriteRender`, `Transform`, `Animator`, `Body`, `LineRenderer`, etc.).

| Operation | API |
|---|---|
| Create entity | `Entity::Create()` (uninitialised), `Entity::CreateSprite(spriteName)`, `Entity::CreateAnimatedSprite(animName, stateName)` |
| Add component | `e.Add<T>(args...)` — no-op if component already present |
| Add and get | `e.AddGet<T>(args...)` — returns pointer, gets the existing one if any |
| Get | `e.Get<T>()` (nullptr if absent), `e.GetNoCheck<T>()` (assumes present) |
| Remove | `e.Remove<T>()` |
| Destroy | `e.Destroy()` — also destroys every child |
| Query | `Entity::View<T1, T2, ...>(entt::exclude_t<E1, E2, ...>{})` |
| First-only | `Entity::GetFirst<T>()` (handy for "data" singleton components) |
| Count | `Entity::Count()`, `Entity::CountOf<T>()` |
| Hierarchy | `parent.AddChild(child)`, `parent.RemoveChild(id)`, `child.Unparent()` |

`PointableComponent` macro (see [ECS/Components.h](../include/SandCastle/ECS/Components.h)) tags a component with `in_place_delete = true`, guaranteeing stable pointers — slightly slower iteration, but required if you intend to cache `T*` somewhere.

## Systems

Inherit `System` ([ECS/System.h](../include/SandCastle/ECS/System.h)). Override only what you need:

```cpp
class MySystem : public System {
public:
    void Start() override;          // before first update
    void Update() override;         // every frame
    void FixedUpdate() override;    // fixed step (Systems::SetFixedUpdateTime)
    void LateUpdate() override;     // after every Update/FixedUpdate
    void OnImGui() override;        // RENDER THREAD — only ImGui calls
    bool OnEvent(SDL_Event& e) override; // return true to consume
    int  GetUsedMethod() override { return Updt | LateUpdt; } // optional opt-in
};
```

Push with `Systems::Push<MySystem>(args...)` — returns the created instance. `Systems::Get<T>()` retrieves it later. `Systems::Remove<T>()` queues for removal at the next safe point.

**Priority**: higher priority runs first within each phase. `SetPriority(n)` from the constructor; default 0 means "auto-assigned in negative based on push order" (so push order is preserved).

`OnImGui` is the only hook that runs on the render thread — every other hook runs on the main thread.

## Signals

`Signal<T>` ([Core/Signal.h](../include/SandCastle/Core/Signal.h)) is the engine's pub/sub primitive.

```cpp
Signal<MyPayload*> mySignal;

// listener
mySignal.Listen(&MyClass::OnIt, this, SignalPriority::medium);

// broadcaster
MyPayload p{...};
mySignal.Send(&p);
```

- `Listen(memberFn, obj, priority)` and `Listen(freeFn, priority)` are both supported.
- Duplicate `(obj, method)` pairs are silently ignored on listen.
- `StopListen(obj)` removes every listener bound to that object — common pattern in destructors.
- `T` is whatever payload type you choose; engine uses pointers (`InputSignal*`, `UiElem*`, `LangSignal*`, `Vec2u`, `bool`, etc.).
- Priority enum: `high < medium < low`. Within a priority level, dispatch order is the insertion order.

`Delegate<Ret, Obj, Args...>` ([Core/Delegate.h](../include/SandCastle/Core/Delegate.h)) is the lower-level wrapper used by `Signal` and `WorkerThread`. Use it when you need to call a method/function later with optional pre-bound args.

## State machines

The engine ships `StateMachine<T>` ([ECS/StateMachine.h](../include/SandCastle/ECS/StateMachine.h)), one per enum type, registered in the global `States` registry ([ECS/States.h](../include/SandCastle/ECS/States.h)) with `States::Push<T>()`. Transition with `States::Set<T>(value)`; read with `States::Get<T>()`. `SetState` fires Exit callbacks on the outgoing state, then Enter callbacks on the incoming one.

`GameSys<D, A>` ([ECS/GameSys.h](../include/SandCastle/ECS/GameSys.h)) subclasses register per-state callbacks from `LinkCallbacks()` via `PushEnter/PushExit/PushUpdate/PushLateUpdate/PushFixedUpdate(state, &Sys::Method)`.

**Timed per owner.** While `Systems::SetProfilingEnabled(true)`, each `PushUpdate`/`PushFixedUpdate`/`PushLateUpdate` callback is timed under its owner, the class whose method was pushed (`BurnSys`, `AirSys`...): `Systems::GetStateProfiles()` lists them like `GetProfiles` (name, priority of the owner when it's a pushed system, `updateMs`, `fixedMs` summed over the substeps, `lateMs`). Their times are inside the `States` row of `GetProfiles`: to show the frame by system, drop that row and add these. Enter/Exit callbacks aren't split (they run inside whoever calls `SetState`). Off, a dispatch reads one bool (`StateTiming::on`); Distrib pushes no owner and never times (games build without the engine's defines, so the template checks the lib's flag instead of a define). Sample: `Tests/src/ProfilingHooksTest.h`.

### Data scope

A `GameSys` can declare the lifetime of its data entity declaratively:

```cpp
void XSys::LinkCallbacks()
{
    SetScope(GameState::Run);                       // single state
    // SetScope({GameState::Run, GameState::Pause}); // or a set of states
    PushEnter(GameState::Run, &XSys::OnEnterRun);
    PushExit(GameState::Run, &XSys::OnExitRun);
}
```

The engine then owns `_d`'s lifetime: `CreateData()` runs when the machine enters the scope (before that state's Enter callbacks, so every Enter handler — of any system — can rely on scoped data being alive), and `DeleteData()` runs when it leaves the scope (after the state's Exit callbacks, so Exit handlers can still read `_d`). Transitions between two states of the same scope keep the data alive. If the machine is already in a scope state when `SetScope` is called, the data is created immediately.

**The rule for games** (`rules/systems.md`, checked by archlint's `data-scope`):
- A system whose Data lives with a state (or a set of states) uses `SetScope`. Never `CreateData` in an Enter handler and `DeleteData` in an Exit handler: that is easy to get wrong when states are left and re-entered (a main menu, a restart), and every Enter handler of every system can rely on scoped data already being alive.
- Manual `CreateData` / `DeleteData` only in two cases, each with a comment saying why:
  - App-wide Data (a settings system: created in `OnStart`, never deleted).
  - Session Data, whose life follows an event rather than a state: it must survive leaving a scope and coming back (Run -> Menu -> "Resume" -> Run), so `SetScope(Menu)` won't do (created before any run exists, and "New game" can't reset it) and app-wide won't either (never deleted). Created and deleted on the event itself (new game, quit to menu, level load/unload) or in a method it calls, never in a `Push*` Enter/Exit handler:

    ```cpp
    // Session: lives from New game until Quit to menu, across Menu and Resume.
    void RunStatsSys::LinkCallbacks()
    {
        Listen(sys(MenuSys)->newGame, &RunStatsSys::OnNewGame);
        Listen(sys(MenuSys)->quitToMenu, &RunStatsSys::OnQuitToMenu);
    }
    void RunStatsSys::OnNewGame()    { if (_d) DeleteData(); CreateData(); } // a fresh session
    void RunStatsSys::OnQuitToMenu() { DeleteData(); }
    ```

    Readers outside the session (a menu showing "Resume") check `_d` first.
- One scope per system, one enum type; a scoped system never calls `CreateData`/`DeleteData` itself.
- madman predates the rule and keeps its manual systems as they are (the check is opt-in: `"data_scope": true` in a game's `archlint.json`; the scaffold sets it).

Under the hood this is `StateMachine<T>::PushScope(states, onEnterScope, onExitScope)`, usable directly for non-data scope needs.

### State change with a fade

`States::Set` is instant: Exit, scope changes and Enter all run in that call. For a fade, don't add an in-between state per game; one state-agnostic system does it:
- `FadeSys` (bare `System`, or a `GameSys` with app-wide Data) draws a full-screen black quad or UI image above everything (its own top layer or canvas) and keeps a phase (`Idle`, `Out`, `In`), a timer and the pending target state.
- `FadeSys::FadeTo(GameState next)`: if not idle, ignore (or replace the target); else phase `Out`, timer 0, remember `next`.
- In its `Update` (every frame, every state): `Out` raises the alpha with an easing curve (`Core/Easing.h`) over the fade time using `Time::UnscaledDelta()` (so a paused game still fades); at 1, call `States::Set(next)` on that fully black frame (the heavy Exit/Enter work hides there), then phase `In`, which lowers the alpha back to 0, then `Idle`.
- Game code calls `sys(FadeSys)->FadeTo(GameState::Menu)` instead of `States::Set`. Input that must not act mid-fade checks `sys(FadeSys)->Busy()`.
- Scoped Data follows the states as usual: the old state's Data stays alive through the fade-out and is deleted in the `Set`, the new one is created there, before the fade-in shows it.

## Threading

The threads in a typical run:

| Thread | Responsibilities |
|---|---|
| Main | Game logic. `System::Start/Update/FixedUpdate/LateUpdate/OnEvent`, ECS, Audio API, Input dispatch, Ui creation. |
| Render | OpenGL context. `Renderer2D::*Thread()` private functions, `System::OnImGui()`. |
| Job pool | `Jobs::Run` / `Jobs::ParallelFor` work (see [Job pool](#job-pool)), and Box2D's solver while the world steps. |

`WorkerThread` ([Core/Worker.h](../include/SandCastle/Core/Worker.h)) is a generic single-thread queue you can spawn for background tasks. Used internally by `RenderQueue`. Keep it for long-lived non-ECS threads; per-frame work and ECS reads go to the job pool.

Rules:
- Main thread queues data for the render thread via `Renderer2D::PushQuad`, `Renderer2D::CreateSubTexture`, `Renderer2D::AddLayer`, etc. Each one is internally posted as a Worker task — safe to call from game logic.
- Don't issue raw GL from the main thread. Don't touch ECS from `OnImGui`.
- `Renderer2D::Wait()` drains the render thread. Engine calls it once at shutdown; you rarely need to.

### ECS off the main thread: storages are warmed

EnTT creates a type's storage the first time it's touched, by inserting into the registry's pool map, even on a plain read (`View`, `GetNoCheck`). A first touch from a task while another thread uses the registry corrupts that map. So the engine creates every storage up front:
- Every `Entity` template that reaches a storage (`View` with its other and excluded types, `Get`, `GetNoCheck`, `GetFirst`, `Add`, `AddGet`, `Remove`, `DestroyAll`, `CountOf`) names `StorageWarmer<T>::registered`. That static member's initializer adds a "create this storage" function to a list when the program starts; the list is a function-local static, so static-init order doesn't matter. Naming it only takes its address: no instruction per call (checked on the Release code of `Entity::Get<T>()`).
- `Engine::Launch()` calls `Entity::WarmAll()` on the main thread, after the game's init and before the first frame. From then on the pool map never changes, and tasks may read the registry.
- Debug builds: off the main thread, `View`/`Get`/`GetNoCheck` look the storage up without creating it and log an error naming the type if it doesn't exist (a task started before `WarmAll`, or a type only reached through the raw registry).
- What isn't listed: types reached only through `Entity::registry` directly. Go through `Entity`. A task started before `Engine::Launch()` calls `Entity::WarmAll()` first (calling it again is harmless).
- Warming covers the pool map only. Creating, destroying, adding or removing while a task iterates is still a race: wait the task first (dev builds check it, see [ECS checks](#ecs-checks-dev-builds)).

### Job pool

One shared pool ([Core/Jobs.h](../include/SandCastle/Core/Jobs.h), [src/Core/Jobs.cpp](../src/Core/Jobs.cpp)) instead of a thread per system.
- **Size:** `min(hardware_concurrency() - 2, 16)`, at least 1 (the 2 are main and render; the cap because more threads rarely help a frame and code quietly assumes a max). `EngineSettings::jobThreads` / JSON `job_threads` overrides it (0 = auto; may exceed 16, for testing). Started by `Engine::Init` before the game's init (so `Start`/`OnStart` can run jobs), stopped after `Systems::Kill`, before the registry goes. A `Run` with no pool (a headless test) starts it with the default size.
- **`Jobs::Run(name, fn, kind)`** queues one job and returns a `JobHandle` (cheap to copy; a default one is done). Names are string literals: they key the wait ledger and error messages.
- **`Jobs::ParallelFor(name, count, minChunk, fn(begin, end), kind)`** is one job split into chunks of at least `minChunk` (about 64 chunks). The chunk bounds depend only on `count` and `minChunk`, never on the thread count, so results don't change with the machine.
- **Waiting helps.** `handle.Wait()` and `Jobs::WaitEcsReaders()` run the waited job's still-queued work on the waiting thread, so a job may `ParallelFor` and wait on it, even with a pool of one thread. A wait never picks up an unrelated job (the main thread doesn't get stuck in someone else's long job).
- **`JobKind::EcsReader`** marks a job that reads the registry (rule D: it only reads; it writes its own output, which the main thread applies after the wait). A reader is *live* from `Run` until it is waited (its handle's `Wait` or `Jobs::WaitEcsReaders()`), not until it finishes, so a missing wait is caught every time. `Jobs::LiveEcsReaders()` / `FirstLiveEcsReader()` give the count and the oldest one (name, and where it was run in dev builds). `Jobs::WaitEcsReaders()` waits only readers; plain jobs keep running. Call it before structural changes (create, destroy, add, remove).
- **Wait ledger** (dev builds, not `SANDCASTLE_DISTRIB`): `Jobs::SetWaitLedger(true)` times every wait per call site x job name x waiting thread (ms, and "blocks": waits over 2 microseconds). `JobWait::thread` is the thread that waited: `JobThread::Main` (tagged by `Engine::Init`), `Render` (tagged by the render thread's init), `Pool` (a job waiting on its own `ParallelFor`), or `Other` (a thread of the game's; `Jobs::TagThisThread` tags one, `Jobs::ThisThread` reads the tag, `ToString(JobThread)` names it). `Jobs::DrainWaits(rows)` adds the rows into yours and empties the ledger. Distrib has no ledger code; the `source_location` arguments are unused there.
- **Run times** (dev builds): `Jobs::SetRunTimes(true)` times every job's work, chunk by chunk, wherever it runs (a pool thread, or a thread helping in a wait). `Jobs::DrainRuns(rows)` adds what ran since the previous drain into your `JobRun` rows (by job name: `ms` summed over the threads, `waiterMs` the part waiting threads ran, `chunks`) and returns a `JobPoolUse`: `wallMs` since the previous drain, `busyMs` the pool's threads spent in jobs, `threads`, and `busyShare` = busyMs / (wallMs x threads). Drain it once a frame for ms a frame. Cost while on: two clock reads per chunk into a table of the running thread's own (made on its first chunk; 64 names a thread, more share an "(other jobs)" row); no lock and no allocation per job. Off: one relaxed atomic load per chunk. Turning it on or off restarts both readers' intervals.
- **`Jobs::ShowImGui()`** (call from an `OnImGui`) is a "Jobs" window: pool size, live readers, a run-times switch with the jobs' totals and the pool's busy share since its "Reset runs", a waits switch and the waits slowest first, with the thread that waited. Its totals are kept apart from `DrainWaits` and `DrainRuns`.
- Jobs are `std::function`s: one allocation per job, fine at tens a frame. Use `ParallelFor`, not a job per element.
- **Box2D uses the pool.** While `PhysicsSystem` steps the world (in its `Update`, on the main thread), Box2D's tasks run as plain `"Box2D"` jobs (never `EcsReader`: they touch no ECS): each is a `ParallelFor` in at most `Physics::GetWorkerCount()` chunks, and Box2D's finish is the job's `Wait` (it shows in the wait ledger under `Physics.cpp`). Worker count: `Physics::SetWorkerCount` / EngineSettings `physicsWorkers` / JSON `physics_workers`, 0 = automatic `min(4, pool threads + 1)`, 1 = all on the main thread; past 4 Box2D gains little. Box2D's solver workers spin-wait on each other for the whole solve, so they can hold up to `workers` pool threads during it: other jobs queued then wait behind them. A long job already on the pool only takes away the speedup (Box2D's worker 0 can do the whole solve on the main thread). No deadlock with any pool size. How the worker index is handed out, and why it's safe: the comment above `EnqueueBox2DTask` in [src/Physics/Physics.cpp](../src/Physics/Physics.cpp) (re-check it on a Box2D update).

### ECS checks (dev builds)

With `SC_ECS_CHECKS` (the engine's Debug and Release; each game sets it in its own Debug and Release, the scaffold does), every structural change stops when it runs off the main thread or while an `EcsReader` job is live (run, not yet waited): `Entity::Create`, `Destroy`, `DestroyAll`, `Add`, `AddGet`, `Remove`. Stopping: `LOG_ERROR` (flushed) with the change's call site, why (off the main thread, and/or the live reader's name and where it was run) and a short stack, then a debugger break, or `abort()` without a debugger. Distrib and Demo don't define it: no code at all (checked on the Release-vs-Distrib code of a function calling `Add<T>()`: Distrib is the same, instruction for instruction, as before the checks).
- **The fix is a wait:** `Jobs::WaitEcsReaders()` (or the reader's `handle.Wait()`) before the change. From a job, never change the registry: write your own output and let the main thread apply it (rule D).
- **Where it lives:** `Create`/`Destroy` check inside the lib ([src/ECS/Entity.cpp](../src/ECS/Entity.cpp)); their signatures can't change (games built without the define link the same lib), so they report their return address, resolved to file:line through the debug symbols (DbgHelp; needs the `.pdb`). The header templates (`Add`, `AddGet`, `Remove`, `DestroyAll`) check when the *game* defines it, with a defaulted `std::source_location` argument: no existing call changes. A parameter pack can't be followed by a defaulted argument, so `Add`/`AddGet` have one overload per argument count (0 to 4) forwarding to `AddAt`/`AddGetAt`; 5+ arguments still check, with the call site from the stack only.
- **Not seen:** old `WorkerThread` readers (join them by hand), writes to component values from a job (rule D), and changes that move memory a live reader follows (growing a container, a string): those crash and aren't checked.
- **Tests:** `Entity::SetEcsCheckFailHandler(fn)` gets the message instead of stopping (the change then goes on). See `Tests/src/EcsChecksTest.h`.
- A game that sets `SC_ECS_CHECKS` but links the Distrib lib gets a link error (`Entity::CheckMutation` is missing): set it only in configs that link the Debug or Release lib.

## Serialization

`Serializable` ([Core/Serialization.h](../include/SandCastle/Core/Serialization.h)) is the interface — `void Deserialize(Serialized&)` + `Serialized Serialize()`.

`Serialized` wraps `nlohmann::json` plus error tracking (`HadLoadError`, `HadParseError`, `HadGetError`). Typical pattern:

```cpp
Serialized cfg("save.json");
if (cfg.HadLoadError()) { /* fallback */ }
auto value = cfg.GetFloat("hp");
if (cfg.HadGetError()) { /* missing field */ }
auto sub = cfg.GetObj("stats");
auto list = cfg.GetObjArray("inventory");
```

`Serializable::DeserializationError()` lets implementations report semantic failures back to callers.

Engine types implementing `Serializable`: `EngineSettings`, `TextureImportSettings`, `Animation`, `Button`, `ButtonBindings`, `InputMap`.

## Hot-paths and pitfalls

- **Don't capture `Sprite*` then reload assets** without going through `Assets::HotReload` — pointers stay valid because Assets keeps the sprite map stable.
- **Don't capture `Texture*` returned by `Renderer2D::CreateSubTexture` until the next frame.** The actual creation is deferred onto the render thread; the pointer is filled in once the render thread services the request. Wait one `Renderer2D::Process()` cycle (or call `Renderer2D::Wait()`).
- **`TypeId::GetId<T>()` is not stable across builds** — never serialize it.
- **Add components in deterministic order** when you cache pointers across systems. EnTT relocates non-pointable components on growth.
- **Set `Body` layer/mask BEFORE adding colliders**. Changing them after has no effect today.
- **`Camera::main` is a raw pointer.** Engine sets it; if you replace it, the renderer follows the pointer at draw time.

## Versioning + saves

`Versioning::Push(version)` before `Engine::Init` records your build version. The engine bakes it into the window title (`appName - <version>`). Use `Versioning::GetAll()` for save-file migration logic.

Save folder: `Roaming(subPath)` returns an absolute path under the platform's per-user save root for this app (e.g. `%LOCALAPPDATA%Low/<appName>/<subPath>` on Windows). The app name comes from `EngineSettings::appName`, with spaces stripped.

## Logging

```cpp
LOG_INFO("Loaded {0} entities in {1}ms", count, ms);
LOG_WARN(...); LOG_ERROR(...); LOG_TRACE(...);
ASSERT_LOG_ERROR(condition, "message {0}", arg);
```

All macros use `fmt`-style. Compiled out when `SandCastle_NO_LOGGING` is defined ([Core/Log.h](../include/SandCastle/Core/Log.h)).

`LOG_ERROR` and `LOG_WARN` flush immediately — `LOG_INFO`/`LOG_TRACE` don't. Errors bring the logger up to an `assert` via `ASSERT_LOG_ERROR`.

Everything goes to the console and to `logfile.txt` (next to the exe). Errors can't be missed in Debug and Release: every error logged (the engine's missing sprite / texture / anim / shader, a JSON load error, the game's own `LOG_ERROR`) is counted, and the count shows in red in the window's top-right corner, "3 errors, see logfile.txt". It's drawn on ImGui's foreground list, so it stays even with the F10 overlay hidden. `Log::ErrorCount()` reads it. A game can hide it: `EngineSettings::showErrorCount = false` (JSON `"show_error_count": false`) or `Renderer2D::SetErrorCountShown(false)` at any time; then nothing is drawn, the count and the log stay. Compiled out of Distrib (and so of a game's Demo, which links the Distrib lib): no count, nothing on screen, `ErrorCount()` returns 0. Code: a counting spdlog sink in [src/Core/Log.cpp](../src/Core/Log.cpp), drawn by `DrawErrorCount` in [src/Render/Renderer2D.cpp](../src/Render/Renderer2D.cpp).

## Profiling

Wrap a region:

```cpp
START_PROFILING("PhysicsStep");
physics.Step(dt);
STOP_PROFILING("PhysicsStep");
```

Macros compile out unless `SC_PROFILING` is defined. Read back with `Profiling::GetLastCycleMs(name)` or dump everything with `Profiling::LogAllClocks()`. The clocks map (`Profiling::clocks`) is main-thread only: `StartClock` inserts into it.

### Frame clocks

`Profiling::GetFrameClocks()` reads the engine's own frame clocks from any thread (an `OnImGui` on the render thread, a job), from the first frame on: each is an atomic, written once a frame (the engine's Debug and Release, `SC_PROFILING`; all zero in Distrib). In ms:

| Field | Thread | What |
|---|---|---|
| `frameMs` | main | `Systems::Update` start to after `Renderer2D::Process` (`"frame_time"` in the map) |
| `cpuMainMs` | main | `Systems::Update` start to before `Renderer2D::Process` (`"cpu_main"`) |
| `renderWaitMs` | main | in `Renderer2D::Process`, waiting for the render thread to finish the previous frame |
| `cpuRenderMs` | render | its whole frame (`"cpu_render"`) = `renderWorkMs + readbackPollMs + swapMs` |
| `renderWorkMs` | render | its own work: compute pass, batching, drawing, layers, post, ImGui |
| `readbackPollMs` | render | `ComputeRuntime::PollReadbacks`: the compute readbacks' fences and copies |
| `swapMs` | render | the buffer swap (`SDL_GL_SwapWindow`), where vsync and a GPU running behind block |

`mainFrame` / `renderFrame` count the frames each thread finished. The render values are of the frame the render thread last finished, usually one behind the main values; a read may catch one field from the frame before (fine for a view averaged over frames). Reading the split: a big `swapMs` is vsync or the GPU (the GPU profile, [RENDERING.md#stats](RENDERING.md#stats), tells which); a big `renderWorkMs` is the render thread's CPU; a big `renderWaitMs` is the main thread waiting on the render thread. The map's `"cpu_render"` is now written by the main thread, from these.

The rest of a frame view: per-system times (`Systems::GetProfiles`, and `GetStateProfiles` for the state-bound callbacks, see [State machines](#state-machines)) and the job pool's run times and waits (`Jobs::DrainRuns`, `Jobs::DrainWaits`, see [Job pool](#job-pool)).
