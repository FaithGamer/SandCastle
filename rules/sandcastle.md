# SandCastle game rules (always loaded)

These files are copies. Never edit them here: edit the masters in `C:\dev\SandCastle\rules\`, then sync.
The other rule files load by themselves when you read or edit a matching file.

## The four layers (one domain = up to four files)
- System `src/system/XSys.h/.cpp`: logic, entities, input, UI. Inherits `GameSys<XData, XAsset>`, or bare `System` when state-agnostic.
- Data `src/data/XData.h`: the system's runtime state, one ECS singleton (`_d`).
- Asset `src/asset/XAsset.h`: loaded handles and JSON templates (`_a`).
- Component `src/component/X.h`: per-entity state.

## Hard rules (in full in `systems.md`, `threading.md`, `ui.md`, `balance.md`, `files.md`, `shaders.md`)
1. A `GameSys` holds no member data (`Signal<...>` aside): state on `XData`, handles on `XAsset`.
2. Every sprite, anim, sound, font lives on `XAsset`, loaded once in `LoadAssets()` (`Textual` and `Init*.cpp` aside).
3. Each Data is a singleton owned by the ECS: no `_instance`, `GetInstance()`, `XSys::Get()`, static pointers.
4. No globals beyond `Systems` and `States`.
5. Cross-system access goes through the owning system's getters; never store `OtherSys*`, never read another `_a`.
6. Run ECS readers as `JobKind::EcsReader` jobs; call `Jobs::WaitEcsReaders()` before any structural change (dev
   builds stop if you forget). Old `WorkerThread` readers: join them by hand. `OnImGui` runs on the render thread: no structural
   ECS change there, queue it for `Update` (`threading.md`).
7. Storages are warmed by the engine: reach components through `Entity`, never the raw `Entity::registry` (`threading.md`).
8. A state-bound method is never named `Update`, `FixedUpdate` or `LateUpdate`.
   Data that lives with a state uses `SetScope(state)` in `LinkCallbacks`, never `CreateData`/`DeleteData` in Enter/Exit
   handlers; manual only for app-wide Data or session Data created/deleted on an event (new game, quit to menu), with a comment why (`systems.md`). madman's existing systems stay manual.
9. `Ui::` only in `*Ui.cpp`, `InitUI.cpp` and DevSys. Raw ImGui only in `DevSys::OnImGui()`.
10. Tuning numbers live only in `assets/balance/*.json`. Variants are `int` indices in JSON array order.
11. Shaders: nothing the GLSL spec leaves undefined, even if NVIDIA renders it (`shaders.md`).
12. Register every new `src/` file in the `.vcxproj` in the same change.
13. Files: about 1,500 lines per `.cpp`, 400 per `.h`. Split by topic (`XSysDraft.cpp`), never by number (`XSys2.cpp`).

## Building
- Never run a full build or a link: the user builds. Compile only the `.cpp` files you changed (compile only).

## The engine
- Engine: `C:\dev\SandCastle\SandCastle` (index: its `CLAUDE.md`, docs in `docs/`, `/// @brief` on every public API).
- Engine changes: ask for them, never edit the engine from a game. SandCastle's planner schedules them.

## Releases
- When a version goes public (Steam build, demo, playtest), tag the game commit `v<version>` (the newest
  `Versioning::Push`) and the SandCastle commit it was built against `<game>-v<version>`. Never move a tag.
