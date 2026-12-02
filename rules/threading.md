---
paths:
  - "src/system/**"
  - "src/data/**"
  - "src/asset/**"
  - "src/component/**"
---

# Threading and the ECS

EnTT is not thread-safe. Single-threaded code may change the registry freely (see `systems.md`); these rules are for
code that runs ECS work on another thread (`Jobs` of kind `EcsReader`, or old `WorkerThread` tasks).

## Rule 6. Wait ECS readers before structural changes

Run a task that reads the registry as a job of kind `JobKind::EcsReader` (`Jobs::Run` or `Jobs::ParallelFor`,
`Core/Jobs.h`). Before any structural change (`Entity::Create`, `Destroy`, `DestroyAll`, `Add`, `AddGet`, `Remove`),
call `Jobs::WaitEcsReaders()`, or the job's own `handle.Wait()`. A reader counts as live from `Run` until it is waited,
even once it has finished, so a missing wait is caught every time, not only under load.

Dev builds stop if you forget. With `SC_ECS_CHECKS` (the game's Debug and Release; the scaffold sets it), a structural
change while a reader is live, or from any thread but the main one, logs the call site and the live reader (its name
and where it was run), then breaks into the debugger, or aborts without one. Distrib and Demo: no check, no cost.

Old `WorkerThread` readers: the engine doesn't see them, so they still need a manual join before structural changes.
Either push the mutating system **after** the worker's owner in `InitSystems.cpp` (push order = update order; the owner
joins its worker in its own `Sync*` step), or call the owner's wait (`sys(WorkerOwner)->WaitWorker()`) at the top of
your phase. Read the comment at the top of `InitSystems.cpp` before reordering systems. A background thread that
touches no ECS (float buffers, a snapshotted list, the network) stays out of this: keep it that way.

`System::OnImGui` runs on the render thread, not the main one: never create, destroy, add or remove entities or
components from it (a dev-window spawn button, say). Queue the request and apply it in `Update`. Dev builds stop on it.

## Rule 7. Storages are warmed by the engine

The first touch of a component type creates its storage in the registry's shared pool map, even on a plain read; from
a task, that corrupts the map. The engine prevents it: every type the code reaches through an `Entity` template
(`View`, `Get`, `GetNoCheck`, `GetFirst`, `Add`, `AddGet`, `Remove`, `DestroyAll`, `CountOf`) is listed when the
program starts, and `Engine::Launch()` creates every storage on the main thread before the first frame
(`Entity::WarmAll()`). There is no list to keep by hand.
- Reach components through `Entity`, never the raw `Entity::registry`: a type reached only that way isn't listed.
- A task started before `Engine::Launch()` calls `Entity::WarmAll()` first (warming twice is harmless).
- Debug builds log an error naming the type when a task reads a storage that doesn't exist yet.
- An old hand-kept warm list still works (warming twice is harmless); drop it when convenient.

## Rule D. An ECS task only reads

A task running off the main thread only **reads** components. It writes its results into its own output buffer on its
system's Data; the main thread applies them (creates, destroys, changes components) after the wait. Never create,
destroy, add, remove, or write a component from a task (dev builds stop on the first four, see rule 6).

While a reader is live, the main thread may change plain values in the components it reads (a position, a float: the
task may see them a frame stale or half-updated, which is accepted), but never anything that moves memory: don't grow
or shrink a container, change a string, or swap a pointer the task follows. That one crashes, and isn't checked.
