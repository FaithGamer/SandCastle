---
paths:
  - "src/system/**"
  - "src/data/**"
  - "src/asset/**"
  - "src/component/**"
---

# Threading and the ECS

EnTT is not thread-safe. Single-threaded code may change the registry freely (see `systems.md`); these rules are for
code that runs ECS work on another thread (`WorkerThread` tasks today).

## Rule 6. Join ECS-reading tasks before structural changes

> Today's rule. **Replaced by the engine once S10 lands** (dev-build ECS checks and the shared job pool:
> `Jobs::WaitEcsReaders()`). Update this section then.

A worker task that iterates the ECS must be joined before any system in the same phase creates or destroys entities
or adds or removes components. `Entity::Create()` / `Destroy()` racing a worker's `Entity::View<>` is undefined
behaviour and gives load-dependent crashes. Either:
- push the mutating system **after** the worker's owner in `InitSystems.cpp` (push order = update order; the owner
  joins its worker in its own `Sync*` step), or
- call the owner's wait (`sys(WorkerOwner)->WaitWorker()`) at the top of your phase, before any structural change.

Read the comment at the top of `InitSystems.cpp` before reordering systems. A background thread that touches no ECS
(float buffers, a snapshotted list, the network) stays out of this: keep it that way, or join it like the others.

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

This rule stays after S8 and S10. A task running off the main thread only **reads** components. It writes its results
into its own output buffer on its system's Data; the main thread applies them (creates, destroys, changes components)
after the wait. Never create, destroy, add, remove, or write a component from a task.
