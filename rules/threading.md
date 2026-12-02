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

## Rule 7. Warm every storage on the main thread

> Today's rule. **Replaced by the engine once S8 lands** (automatic pool warming: every component type is created
> before the first frame). Update this section then.

`Entity::View<T>()`, `Entity::Get<T>()` and `Entity::GetFirst<T>()` are **not** read-only: the first time a type is
touched, EnTT inserts its storage into the registry's shared pool map, from whichever thread got there first. A type
first touched inside a worker task, or on the main thread while a worker runs, corrupts the map for everyone; the crash
lands in `dense_map::insert_or_do_nothing`, far from its cause. Rule 6 doesn't cover it: plain reads do it.

The fix: one warm-up function, called on the main thread at startup before any worker exists, that calls
`Entity::View<T>()` for every type and discards the view.
- **Every new component type goes in that list**, and every Data type reached through `Entity::GetFirst<T>`
  (that path creates the storage even when the Data doesn't exist).
- A new worker task is safe only if every type it can touch, directly or through `Entity::Get<T>`, is already warm.

## Rule D. An ECS task only reads

This rule stays after S8 and S10. A task running off the main thread only **reads** components. It writes its results
into its own output buffer on its system's Data; the main thread applies them (creates, destroys, changes components)
after the wait. Never create, destroy, add, remove, or write a component from a task.
