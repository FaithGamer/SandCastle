---
paths:
  - "src/system/**"
  - "src/data/**"
  - "src/asset/**"
  - "src/component/**"
---

# Systems, Data, Assets, Components

Engine API: `C:\dev\SandCastle\SandCastle\CLAUDE.md` and the `/// @brief` in each header. Read briefs, don't grep.

## The layers

| Layer | File | Holds |
|---|---|---|
| System | `src/system/XSys.h/.cpp` | Logic, entity creation/destruction, input listening, UI orchestration |
| Data | `src/data/XData.h` | Runtime state: counts, flags, accumulators, UI handles |
| Asset | `src/asset/XAsset.h` | Loaded handles: sprites, anims, sounds, layer ids, JSON templates |
| Component | `src/component/X.h` | Per-entity state |

- A system inherits `GameSys<XData, XAsset>` and reaches its state through `_d->` and `_a->`. `NoData` / `NoAsset`
  skip one.
- A **state-agnostic** system (same behaviour in every state: DevSys, hover dispatch, event routers) inherits bare
  `System`. It may hold members, but still prefers reading other systems' Data over caching.
- Register each system in `src/InitSystems.cpp` with `Systems::Push<XSys>()`. Push order is update order, and a
  signal's broadcaster must be pushed before its listeners.
- Naming: `XSys`, `XData`, `XAsset`, components bare (`Projectile`), templates `XTemplate`, signal payloads `XSig`.
  PascalCase types, camelCase fields and locals, enums nested in their owning struct.
- One system per `.h` + `.cpp` (plus its topic files, see `files.md`). One component per `.h`. One Data and one Asset
  per file; a template struct lives in its Asset's file.
- `PointableComponent` on its own line, no semicolon, in every Data and Asset struct (stable `GetFirst` pointers).
- Data and Asset headers include nothing of the system. Forward-declare in headers, include in the `.cpp`.

## Lifecycle

```
Constructor (Systems::Push)
Start (final on GameSys): LoadAssets() -> LinkCallbacks() -> OnStart()
PostStart()   every system has started: safe to read others, drive the first state change
main loop:    Update / FixedUpdate / LateUpdate / OnEvent / OnImGui
```

| Hook | What goes there |
|---|---|
| `LoadAssets()` | `CreateAssets()`, then every `_a->field = Assets::Get<...>(...)` and every JSON template. |
| `LinkCallbacks()` | `SetScope(...)` (see "Data scopes"), `PushEnter` / `PushExit` / `PushUpdate` / `PushFixedUpdate` / `PushLateUpdate`, signal and input subscriptions. No object creation, no `_d`. |
| `OnStart()` | App-scoped init that needs no other system (an app-wide system's `CreateData()`, with its comment). |
| `PostStart()` | First state transition (`States::Set(GameState::Run)` in MainSys). |
| `OnEnter<State>` | Build UI, state-scoped listeners. `_d` is already alive (the scope created it). |
| `OnExit<State>` | `Entity::DestroyAll<X>()` for what the system spawned, `Ui::Destroy` the roots, `StopListen`. `_d` is still alive; the scope deletes it after. |

`PushEnter(GameState::Run, ...)` routes to `States::Fetch<GameState>()`: the state machine must be pushed in
`InitStates.cpp` first.

### State-bound methods: never `Update`, `FixedUpdate`, `LateUpdate`

Those names are public virtuals on `System`. A method with the same signature overrides them whatever its access or
`override` keyword, so the engine calls it every frame **and** the state machine calls it again: it runs twice per
tick (logic at 2x speed, accumulators too fast). Name state-bound methods `OnRunUpdate`, `OnRunFixedUpdate`,
`OnRunLateUpdate`, or by domain (`HordeUpdate`). Use the bare names only, with `override`, for a method that must run
every frame in every state, and never push it to a state machine as well.

## Data scopes

`_d` exists between `CreateData()` and `DeleteData()`.
- **State-scoped** (the default, and the rule): `SetScope(GameState::Run)` in `LinkCallbacks()`, or
  `SetScope({GameState::Run, GameState::Pause})` for a set of states. The engine creates `_d` on entering the scope
  (before any system's Enter handlers) and deletes it on leaving it (after the Exit handlers); moving between two
  states of the scope keeps it. Leaving the scope resets everything. Never `CreateData()` in an Enter handler or
  `DeleteData()` in an Exit handler (archlint `data-scope`), and a scoped system never calls either itself.
  madman predates this rule: its existing systems keep the manual pattern and are never migrated (archlint's
  `data-scope` is off there; projects turn it on with `"data_scope": true` in `archlint.json`).
  Engine details: `SandCastle/docs/PATTERNS.md`, "Data scope".
- **Another state** (a main-menu system): `SetScope(GameState::Menu)`.
- **App-scoped** (settings, saves): `CreateData()` in `OnStart`, never deleted, with a comment saying why it's
  app-wide (`// App-wide: settings live across every state.`).
- **Session-scoped** (Data whose life follows an event, not a state: "from New game until Quit to menu", "while this
  level is loaded"; it must survive Run -> Menu -> "Resume" -> Run): no `SetScope`; `CreateData()` / `DeleteData()`
  in the event's handler (new game, quit to menu, level load / unload) or a method it calls, never in a `Push*`
  Enter/Exit handler, with a comment saying why it's session-bound
  (`// Session: lives from New game until Quit to menu, across Menu and Resume.`). Example: PATTERNS.md "Data scope".
  App-scoped and session-scoped are the only manual cases.
- A state change with a fade (`States::Set` is instant): one `FadeSys`, see PATTERNS.md "State change with a fade".

Where `_d` is valid:
- `LoadAssets`, `LinkCallbacks`, `OnStart`, `PostStart`: no (unless the system is app-scoped). `_a` is valid from
  `LoadAssets` on.
- Inside the state (enter, its update hooks, exit): yes.
- Signal or input handlers subscribed in `LinkCallbacks`: maybe. Start them with `if (!_d) return;`.
- When unsure, guard.

Restartability: deleting `_d` must reset every gameplay invariant the system owns. Needing a "reset" anywhere else
means the state is in the wrong place.

## Hard rules, in full

1. **A `GameSys` subclass never holds member data.** No pointers, caches, flags, counters, UI handles, accumulators.
   Mutable state goes on `XData`, loaded handles on `XAsset`, per-entity state in a component. A constant never
   tuned at runtime may be a file-scope `static constexpr` in the `.cpp`. Bare `System` subclasses may hold members.
   Allowed on a `GameSys`: `Signal<...>` members, for its lifetime events (see "Signals").
2. **Every sprite, animation, sound, font, layer id lives on `XAsset`**, loaded once in `LoadAssets()` (or a
   `Load*` helper it calls). No `Assets::Get` in gameplay or UI code, no `static Sprite*` caches, no inline lookups.
   Exceptions: `Assets::Get<Textual>` may be called anywhere (localized text is looked up when shown, since the
   language can change), and `Init*.cpp` files may fetch assets.
3. **Each Data is a singleton owned by the ECS**: exactly one entity carries it, reached with
   `Entity::GetFirst<XData>()`. Forbidden: `_instance`, `GetInstance()`, a static self-pointer, a module-level
   `static T*` / `extern T*` to a Data or System, an `XSys::Get()` self-accessor (use `sys(XSys)`). Allowed: a static
   accessor on the Data struct that wraps `GetFirst` (`CurrencyData::Get(Currency::Gold)`): sugar, not new state.
4. **No globals beyond `Systems` and `States`.** Shared state lives on a Data.
5. **Cross-system access goes through the owning system.** Expose templates and derived stats with a public getter
   on `XSys` (`sys(LaserSys)->GetTemplate(type)`). Never store `OtherSys*` on a Data (call `sys(OtherSys)` at the use
   site); never read another system's `_a`. Reading another Data with `GetFirst` is fine; to change its invariants,
   call a method on its owner. DevSys is the one exception: its panels may read and change any Data through
   `GetFirst` (null-checked), as a tweaking surface.

The threading rules are in `threading.md`, file rules in `files.md`.

## Signals

- A direct method call is for a **command** ("fire this"). A `Signal<XSig*>` is for an **event** others may observe.
- The signal lives on whoever owns the event: the system for lifetime events (created, destroyed), the component for
  per-entity events (clicked, landed). The payload `XSig` is a small struct next to the producer, sent by pointer,
  never kept by the listener.
- Subscribe in `LinkCallbacks()` for the system's lifetime and guard the handler (`if (!_d) return;`) rather than
  unsubscribing. State-scoped subscribe / `StopListen(this)` is the rare case, for a listener that truly can't run
  outside its state.

## ECS iteration

Single-threaded code may create and destroy entities and add or remove components while iterating a
`Entity::View<>`, including destroying the current entity. Do it inline; don't collect entities to process after the
loop. Only worker threads and `OnImGui` (render thread) change this (see `threading.md`).

## Asset templates from JSON

N variants of one thing (laser types, enemy kinds) are an `int` index into a `std::vector<XTemplate>` on the Asset,
never an enum.
- The variants come from a balance file (`assets/balance/*.json`), loaded in `LoadAssets()` in array order:
  `t.type = (int)_a->templates.size()` before `push_back`. Index = position in the JSON array.
- The template's `id` string is the source of truth and matches the texture / anim name, so the sprite resolves from
  it (`Assets::Get<Sprite>(t.id + ".png_0_0")`).
- Expose with a bounds-checked getter on the system (`const XTemplate* GetTemplate(int type) const`). To name one
  variant from code, resolve its `id` to its index (`GetTypeId(const String&)`).
- A component stores only the index (`int type`).

## Inputs, state machines, save

- Inputs are bound in `src/InitInputs.cpp`. Listen in `OnEnter<State>` (and `StopListen` on exit) or in
  `LinkCallbacks`; null-check `Inputs::Get(...)`. Read the `InputSignal*` inside the handler, never store it. The
  system that owns the gameplay owns its input.
- Game-wide states: `States::Push<GameState>()` in `InitStates.cpp`, `States::Set` / `States::Get<GameState>()`.
  Per-entity states are nested enums on the component.
- Gameplay state is saved by the central `SaveSys` through each system's `Serialize()` / `Deserialize()`. Non-gameplay
  config (settings) is saved by its own system in its own file under `Roaming(...)`. Never mix the two.
- In a Data struct, fields below a `// serialize` line are saved; fields above are runtime only.
