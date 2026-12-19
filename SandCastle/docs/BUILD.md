# Build

`SandCastle.vcxproj` produces a static library that the consuming game project links against.

## Configurations (x64 only)

| Configuration | Defines | Output |
|---|---|---|
| `x64-Debug` | `SC_PROFILING`, `SC_IMGUI`, `SC_ECS_CHECKS`, `_DEBUG`, `_CONSOLE` | `bin/x64-Debug/SandCastle.lib` |
| `x64-Release` | `SC_PROFILING`, `SC_IMGUI`, `SC_ECS_CHECKS`, `NDEBUG`, `_CONSOLE` | `bin/x64-Release/SandCastle.lib` |
| `x64-Distrib` | `SANDCASTLE_DISTRIB`, `NDEBUG` | `bin/x64-Distrib/SandCastle.lib` |

The vcxproj also has stray `Application` (`x64`) configs left over from an earlier setup — ignore them; the `StaticLibrary` configs above are the live ones.

## Preprocessor defines

| Define | Where set | Effect |
|---|---|---|
| `SC_IMGUI` | Debug, Release | Enables Dear ImGui integration. `Engine::Init` calls `ImGuiLoader::LoadImGui`; `System::OnImGui` is dispatched. |
| `SC_PROFILING` | Debug, Release | `START_PROFILING(name)` / `STOP_PROFILING(name)` macros expand. Otherwise compile to no-op. |
| `SC_ECS_CHECKS` | Debug, Release (the engine's; each game sets it in its own Debug and Release too, the scaffold does) | Dev-build ECS checks: `Entity::Create/Destroy/DestroyAll/Add/AddGet/Remove` stop (log the call site and the live reader, then break or abort) off the main thread or while an `EcsReader` job is live. Create/Destroy check in the lib; the header templates check when the game sets it. A game that sets it but links the Distrib lib gets a link error (`Entity::CheckMutation` is missing). See [PATTERNS.md#ecs-checks-dev-builds](PATTERNS.md#ecs-checks-dev-builds). |
| `SC_FANCY` | client-defined | Enables `sys(T)` macro = `Systems::Get<T>()` in [Core/Fancy.h](../include/SandCastle/Core/Fancy.h). |
| `SANDCASTLE_DISTRIB` | Distrib | Marker for shipping builds. |
| `SandCastle_NO_LOGGING` | client-defined | All `LOG_*` and `ASSERT_LOG_ERROR` macros become no-ops. |
| `SC_SPRITE_EXPORT_KEEPDATA` | client-defined | The sprite exporter's "Keep data" checkbox starts checked (KeepData in the exported `.texture`); unchecked when undefined. Read where the game includes `Tools/SpriteExport.h`. |

The PCH is `src/pch.h` (included as `pch.h`). New `.cpp` files must include it as the first include.

## Vendored dependencies

All shipped under `include/` (headers) + `vendor/` (prebuilt `.lib`). No package manager.

| Library | Use | Header root |
|---|---|---|
| SDL3 | Window, input, events, audio device | `include/SDL3/` |
| glad | OpenGL 4.6 core loader (glad 0.1.36, built by `vendor/glad/glad.vcxproj`; see [regenerating glad](#regenerating-glad)) | `include/glad/` |
| glm | Math (vec / mat / quat) | `include/glm/` |
| EnTT | ECS registry | `include/entt/` |
| Box2D v3.1.1 | 2D physics (C API, built from `vendor/box2d-3.1.1/box2d.vcxproj`) | `include/box2d/` |
| miniaudio | Audio engine | `include/miniaudio/` |
| FreeType | Font rasterizer (used by `Writer`) | `include/freetype/`, `ft2build.h` |
| Dear ImGui | Debug UI (`SC_IMGUI` only) | `include/imgui/` (with SDL3 + OpenGL3 backends) |
| nlohmann/json | JSON | `include/json/` |
| spdlog | Logger | `include/spdlog/` |
| stb_image | PNG/JPG/etc. decode (`stb_impl.cpp`) | `include/stb/` |
| PerlinNoise | Procedural noise | `include/PerlinNoise/` |
| earcut | Polygon triangulation (used by `Polygon2D`) | `include/earcut/` |
| boost int128 | 128-bit integer (`Int128`) | `include/boost/` |
| float16_t | 16-bit float for sprite origin packing | `include/float16_t.hpp` |
| Steamworks SDK | Optional Steam integration (`Steam` class) | `include/steam/` |

### Regenerating glad

The loader is glad 0.1.x (`pip install glad==0.1.36`), core profile, GL 4.6, no extensions, generated from the
Khronos registry's `gl.xml`:

```
python -m glad --profile=core --api="gl=4.6" --generator=c --spec=gl --extensions="" --out-path=<out>
```

Copy `<out>/include/glad/glad.h` to both `include/glad/glad.h` and `vendor/glad/include/glad/glad.h` (the two must
match), and `<out>/src/glad.c` to `vendor/glad/src/glad.c`. `khrplatform.h` stays as it is. glad.lib is a project
reference of `SandCastle.vcxproj`, so the next solution build rebuilds it. (`--reproducible`, glad's packaged spec,
fails to parse on Windows with 0.1.36; the command above downloads the latest `gl.xml`.)

### Built in the solution, without /GL

`SandCastle.sln` builds four vendor projects before the engine: imgui, box2d, glad and SDL3 (`SandCastle.vcxproj`
depends on them). Their x64 libs go to `vendor/bin/x64-Debug` and `vendor/bin/x64-Release`, and the Librarian step
merges them (with freetype and `steam_api64.lib`) into `SandCastle.lib`. The engine's Distrib merges the Release
vendor libs, so the solution's Distrib|x64 builds the vendor projects' Release|x64. FreeType isn't in the solution:
its `freetype.lib` is prebuilt.

The vendor projects build without whole-program optimization (no `/GL`, so no link-time code generation in their
libs). A `/GL` object holds compiler-internal code that only the exact compiler that made it can link: after a Visual
Studio update, a stale vendor lib merged into `SandCastle.lib` made every game's Release link fail (C1047, then
LNK1257 "created by a different version of the compiler"). Plain objects link with any newer compiler. The cost is
small: the hot code (Box2D's solver) is optimised inside its own files and the math helpers are inline headers; only
cross-library inlining at the game's link is lost. imgui is debug UI, glad is a table of GL function pointers, and
SDL3's Release never used `/GL`. The engine itself and the games keep `/GL`, since they're rebuilt together.

**After a Visual Studio update:** in `SandCastle.sln`, Rebuild Solution in Debug|x64 and in Release|x64 (and in
Distrib|x64 if you ship from it). That rebuilds the vendor libs and the engine with the new compiler. Then rebuild
each game. If a game's Release link still says C1047 or LNK1257, some lib in its link was built by the old compiler:
rebuild that project (a `freetype.lib` built with `/GL` would need rebuilding from
`vendor/freetype-2.14.1/builds/windows/vc2010/freetype.vcxproj`; its project doesn't use `/GL` today).

Updating a dependency: drop new headers under `include/`, rebuild the dep's `.lib` into `vendor/`, and update `done.txt`.

`credits.txt` (engine root) lists every library a shipped build carries, with the license notices they require (Dear ImGui is left out: it is only in `SC_IMGUI` builds). Each game's export writes it into the package's root `credits.txt`, after the game's own credits. Adding, removing or updating a dependency means updating this file.

Steamworks is opt-in per game: `vendor/steam_api64.lib` is merged into `SandCastle.lib` by the Librarian step, so games never link it themselves. Games that call `Steam::*` only need to ship `vendor/steam_api64.dll` next to the executable (plus a `steam_appid.txt` for dev runs launched outside Steam). Games that never reference the class have no Steam dependency (the linker drops the object and the import stubs).

## Engine settings

`EngineSettings` ([include/SandCastle/EngineSettings.h](../include/SandCastle/EngineSettings.h)) is a `Serializable`. `Engine::Init` accepts either an in-memory struct or a JSON file path.

JSON keys (see [src/EngineSettings.cpp](../src/EngineSettings.cpp)):

| Key | Type | Default | Meaning |
|---|---|---|---|
| `app_name` | string | `"SandCastle Application"` | Window title prefix and roaming-folder name. |
| `resolution` | int[2] | `[1280, 720]` | Startup window size in pixels. |
| `fullscreen` | bool | `false` | Start fullscreen. |
| `fixed_time_step` | float | `0.01` | Seconds between `FixedUpdate` calls. |
| `texture_import` | object | `TextureImportSettings()` | Default texture import settings (filtering, wrapping, PPU, mipmaps, keepData, lod range). |
| `default_lang` | string | `""` | Active language code (matches a folder under `assets/localized/`). |
| `asset_folder` | string | `"assets/"` | Asset root folder. |
| `job_threads` | int | `0` | Job pool threads. Optional; 0 = automatic (cores - 2, at least 1, at most 16). A set value may exceed 16. |

## Build artefact layout

```
bin/
├── x64-Debug/
│   ├── SandCastle.lib
│   └── int/                ← intermediate object files
├── x64-Release/...
└── x64-Distrib/...
```

Game projects link the appropriate `.lib` and add `include/` (the engine's `include/`) plus the relevant `vendor/*.lib` files for the linked dependencies (SDL3, Box2D, miniaudio static parts, etc. — most ship as headers but a few have prebuilt libs).

## Adding a new engine source file

1. Create `include/SandCastle/<Module>/Foo.h`. Include needed engine headers; add `/// @brief` to every public class/method.
2. Create `src/<Module>/Foo.cpp`. First include is `#include "pch.h"`.
3. Add both to `SandCastle.vcxproj` and `SandCastle.vcxproj.filters` (any IDE handles this).
4. If the new header should appear in an aggregate, add the include line in `include/SandCastle/<Module>.h`.
5. Rebuild.

Two existing exceptions to "source mirrors header path": `src/Render/Bindings.cpp` implements `Input/Bindings.h`, and `src/Physics/Bitmask.cpp` implements `Filter16` from `Core/Bitmask.h`. Don't reproduce these — keep new files mirrored.
