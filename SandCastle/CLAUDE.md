# SandCastle — AI Index

C++ 2D game engine. Static library (`x64-Debug`, `x64-Release`, `x64-Distrib`). OpenGL 4.3+ core (asks for 4.6, falls back to 4.5 then 4.3) + SDL3 + EnTT + Box2D v3 + miniaudio + FreeType + Dear ImGui (debug only).

**Read this file before searching.** Every public class / method has a `/// @brief` in its header — open the header, do not grep. This document maps every concept and file so you can navigate without trial-and-error.

## Repo layout

```
SandCastle/
├── include/                  ← public headers (this is the API surface)
│   ├── SandCastle/           ← engine headers, organised by module
│   │   ├── SandCastle.h      ← umbrella include (game code uses this)
│   │   ├── Core.h, Render.h, ECS.h, Input.h,
│   │   │ PhysicsEngine.h, UIheader.h, Audioheader.h
│   │   ├── Engine.h, EngineSettings.h, Entt.h
│   │   ├── Core/   Render/  ECS/  Input/
│   │   ├── Physics/  UI/  Audio/  Steam/  Tools/  Internal/
│   ├── KHR/  PerlinNoise/  SDL3/  boost/  box2d/  earcut/  entt/
│   ├── freetype/  glad/  glm/  imgui/  json/  miniaudio/  spdlog/  stb/  steam/
│   └── float16_t.hpp, ft2build.h
├── src/                      ← implementation, mirrors include layout
├── vendor/                   ← compiled .lib for vendored dependencies
├── bin/                      ← build output (per-config subfolders)
├── docs/                     ← sub-docs linked from this file
├── SandCastle.vcxproj        ← MSVC project (StaticLibrary)
└── done.txt                  ← chronological dev log (skim, don't trust)
```

Source is mirrored: `include/SandCastle/Render/Texture.h` ↔ `src/Render/Texture.cpp`. Two stray exceptions:
- `src/Render/Bindings.cpp` actually implements `include/SandCastle/Input/Bindings.h`.
- `src/Physics/Bitmask.cpp` implements `Filter16` from `include/SandCastle/Core/Bitmask.h`.

## Sub-docs

- [docs/MODULES.md](docs/MODULES.md) — header → class → source map for every module
- [docs/RENDERING.md](docs/RENDERING.md) — render thread, layers, materials, batching, render targets, PBO streaming
- [docs/ASSETS.md](docs/ASSETS.md) — Assets singleton, asset folder layout, `.texture`/`.anim`/`.textual` files, hot reload, localization
- [docs/UI.md](docs/UI.md) — **mandatory read before writing any UI code** — expert guide: coordinate space, anchor model, layout engine, z-order, frame timing, widgets, gamepad nav, landmines
- [docs/PATTERNS.md](docs/PATTERNS.md) — singletons, ECS, Signal/Delegate, Worker threads, init/shutdown order
- [docs/BUILD.md](docs/BUILD.md) — vendored deps, configurations, preprocessor defines, build artefacts

Games that use the engine: madman (`C:/dev/madman`, public) and girlfriend (`C:/dev/girlfriend`, new). Use madman's code for usage examples of any engine API (search it; its CLAUDE.md is huge, don't read it whole).

Shared by every game, at the repo root (`C:/dev/SandCastle`, one level up from this folder): the master rules (`rules/`, copied into each game's `.claude/rules/sandcastle/`), the new-project scaffold (`scaffold/`) and the tools (`tools/`). The engine's own scripts stay in `SandCastle/tools/`.

## Git rules

- Worktrees are fine: CodeSpeak workers each work in their own (and on its branch). Engine-source tasks: one worker at a time.
- Never commit unless asked (a CodeSpeak worker's brief asks it to).
- Release tags: when a game version goes public (Steam build, demo, playtest), the game repo gets `v<version>` and the SandCastle commit it was built against gets `<game>-v<version>`.

## Build rules

- Never a full build or a link: the user builds in the IDE, to test several workers' work at once.
- Before it reports, a worker compiles only the files it changed (compile only, no link, Debug|x64):
  `python C:/dev/SandCastle/tools/compile_check.py <changed .cpp/.h files>` (a game or the engine; a `.h` also
  compiles up to 5 `.cpp` that include it; the first run in a worktree builds the precompiled header). It prints
  errors and warnings as file:line; exit code 1 on an error. Fix them before reporting.
- A worktree's folders that aren't in git (listed in the project's `worktree.json`) are linked with
  `python C:/dev/SandCastle/tools/worktree_setup.py`, and unlinked with `--remove` before the worktree goes.

---

## "Where do I find...?"

### Engine lifecycle

| Need | File |
|---|---|
| `Engine::Init`, default systems pushed by engine, shutdown order | [src/Engine.cpp](src/Engine.cpp) |
| `EngineSettings` JSON keys (`app_name`, `resolution`, `fullscreen`, `fixed_time_step`, `texture_import`, `default_lang`, `asset_folder`, `job_threads`, `show_error_count` (red on-screen error count, default on; also `Renderer2D::SetErrorCountShown`), `gl_error_check` (dev: glGetError after each render phase and compute command, each error logged once with where; default off, compiled out of Distrib; also `Renderer2D::SetGlErrorCheck`), `physics` (on/off, default on), `physics_step_hz` (default 60), `physics_workers` (Box2D threads, 0 = min(4, job threads + 1)), `physics_units_per_meter` (0 = leave Box2D's 1), `physics_gravity` ([x, y], unset = {0, -9.81}), `physics_max_speed` (0 = Box2D's 400 m/s), `physics_sleep_threshold` (units/s for new bodies, 0 = Box2D's 0.05 m/s)) | [src/EngineSettings.cpp](src/EngineSettings.cpp) |
| Main loop `Systems::Update()` | [src/ECS/Systems.cpp](src/ECS/Systems.cpp) |
| OpenGL context: 4.6/4.5/4.3 core fallback, error box below 4.3, Debug-build GL debug output on both contexts, GL error check for Release (`Renderer2D::SetGlErrorCheck`), driver limits logged at start | [src/Render/Window.cpp](src/Render/Window.cpp) `Window::Init`, [Internal/GLDebug.h](include/SandCastle/Internal/GLDebug.h), see [docs/RENDERING.md](docs/RENDERING.md#opengl-version), [GL errors in Release](docs/RENDERING.md#gl-errors-in-release) |
| Startup loading bar (`LoadingScreen`, set by `EngineSettings::loadingScreen`; opened and completed by `Engine::Init`, closed by the first `Systems::Update`) | [src/Render/LoadingScreen.cpp](src/Render/LoadingScreen.cpp), see [docs/RENDERING.md](docs/RENDERING.md#startup-loading-bar) |
| `pch.h` (engine PCH, distinct from client PCH) | [src/pch.h](src/pch.h) |
| Boot sequence diagram | [docs/PATTERNS.md](docs/PATTERNS.md#init-order) |

### Singletons (all live behind `Singleton<T>::Instance()`; `sys(T)` is **NOT** part of the engine — it's defined by client code via `SC_FANCY` in [Core/Fancy.h](include/SandCastle/Core/Fancy.h))

| Singleton | Header | Source |
|---|---|---|
| `Engine` (static lifecycle) | [Engine.h](include/SandCastle/Engine.h) | [Engine.cpp](src/Engine.cpp) |
| `Log` | [Core/Log.h](include/SandCastle/Core/Log.h) | [Core/Log.cpp](src/Core/Log.cpp) |
| `Assets` | [Core/Assets.h](include/SandCastle/Core/Assets.h) | [Core/Assets.cpp](src/Core/Assets.cpp) |
| `Window` | [Render/Window.h](include/SandCastle/Render/Window.h) | [Render/Window.cpp](src/Render/Window.cpp) |
| `Renderer2D` | [Render/Renderer2D.h](include/SandCastle/Render/Renderer2D.h) | [Render/Renderer2D.cpp](src/Render/Renderer2D.cpp) |
| `Audio` | [Audio/Audio.h](include/SandCastle/Audio/Audio.h) | [Audio/Audio.cpp](src/Audio/Audio.cpp) |
| `Physics` | [Physics/Physics.h](include/SandCastle/Physics/Physics.h) | [Physics/Physics.cpp](src/Physics/Physics.cpp) |
| `Inputs` | [Input/Inputs.h](include/SandCastle/Input/Inputs.h) | [Input/Inputs.cpp](src/Input/Inputs.cpp) |
| `Ui` | [UI/Ui.h](include/SandCastle/UI/Ui.h) | [UI/Ui.cpp](src/UI/Ui.cpp) |
| `Systems` | [ECS/Systems.h](include/SandCastle/ECS/Systems.h) | [ECS/Systems.cpp](src/ECS/Systems.cpp) |

### Modules at a glance (deep dive in [docs/MODULES.md](docs/MODULES.md))

| Module | Aggregate header | What's inside |
|---|---|---|
| Core | [Core.h](include/SandCastle/Core.h) | Assets, Container, Delegate, Easing, Files, Jobs (shared job pool), Log, Math, Noise, Random, Serialization, Signal, Task/Worker, Time, TypeId, Vec, Bitmask, Profiling, Versioning, Roaming, Rate, Int128, Geometry, Hardware, Fancy, std_macros |
| Render | [Render.h](include/SandCastle/Render.h) | Renderer2D, Compute (GPU compute: buffers, storage textures, dispatches of `.comp` shaders (direct or indirect) sampling them or offscreen layers, async tagged readback, sim textures sampled by materials and GPU particle wind, ImGui debug view), ComputeShader, Camera, Shader, Material, RenderOptions, Texture, Sprite, Animation/Animator, SpriteRender, LineRenderer, WireRender, Particle/ParticleEmitter, ParticleSystem, GpuParticleSystem (GPU pools: update and draw cover the live span, `SetLiveSpan`; drawn as instanced quads, `SetGeometryShader` for the old geometry shader; bench `Tests/src/WeakGpuBench.h`), Writer (text), Window, LoadingScreen (startup bar), GpuProfiler (GPU time per render phase and per compute dispatch label, non-distrib), RenderTarget/RenderTexture, VertexBuffer/IndexBuffer/UniformBuffer/VertexArray, Rect, Color, Layer, Beziers |
| ECS | [ECS.h](include/SandCastle/ECS.h) | `Entity`, `EntityId`, `System`, `Systems`, `PointableComponent` macro, `StateMachine<T>`, `States`, `GameSys<D, A>` |
| Input | [Input.h](include/SandCastle/Input.h) | `Inputs`, `InputMap` (dev builds: skips presses ImGui wants, `SetPassThroughImGui`), `Input`/`ButtonInput`/`DirectionalInput`/`TextualInput`, `Bindings`, `Key`/`Mouse`/`Gamepad` namespaces |
| Physics | [PhysicsEngine.h](include/SandCastle/PhysicsEngine.h) | `Physics`, `Body` (+ Static/Kinematic/Dynamic), `Collider` (`Box2D`/`Circle2D` with optional offsets, `Hull2D` convex hulls, `Polygon2D` any outline: convex pieces), raycast/overlap queries (layer mask culled by Box2D; results carry the body's entity, set when it's added to an entity), gravity, units per meter, speed cap, sleep thresholds (`Physics::SetDefaultSleepThreshold`, `DynamicBody::SetSleepThreshold`), `DynamicBody::SetAwake`/`IsAwake`/`GetPointVelocity`, inertia and angular impulses (`GetRotationalInertia`, `ApplyAngularImpulse`, `ApplyImpulseAt`), touching contacts (`Body::GetContacts`: other body + entity, normal, points in world or body frame), stats (`Physics::GetStats`: last step's time, bodies, awake bodies, shapes, contacts, islands, steps taken; main thread), live `Collider::SetMaterial`, stepping at its own rate (`Physics::SetStepRate`, apart from Systems' fixed step) on the job pool (`Physics::SetWorkerCount`) with interpolated Transforms, off switch (`EngineSettings::physics`), `PhysicsSystem`, `ColliderRenderDebugSystem` (`Physics::DrawColliders`: Box2D's debug draw as quads on the DebugLayer) — wraps Box2D v3 (id-based C API) |
| UI | [UIheader.h](include/SandCastle/UIheader.h) | `Ui` builder + `UiCanvas`/`UiTxt`/`UiBtn`/`UiAnimBtn`/`UiImg`/`UiCheckbox`/`UiLoadBar`/`UiFrame` widgets, `UiContext` |
| Audio | [Audioheader.h](include/SandCastle/Audioheader.h) | `Audio`, `Sound`, `HighrateSound`, `SoundHandle` |
| Steam | [Steam/Steam.h](include/SandCastle/Steam/Steam.h) | `Steam` static class + `SteamSettings` — optional Steamworks (achievements, stats, player id/name, language, DLC, overlay, Steam Deck). Opt-in via `Steam::Init` before `Engine::Launch`; every call safe no-op when disabled. `steam_api64.lib` is merged into `SandCastle.lib`; games using it only ship `vendor/steam_api64.dll`. |
| Tools | [Tools/SpriteExport.h](include/SandCastle/Tools/SpriteExport.h), [Tools/TextureHotReload.h](include/SandCastle/Tools/TextureHotReload.h) | `ShowSpriteExport()` ImGui widget (Aseprite → spritesheet); F5 texture hot reload (non-Distrib) |
| Internal | `Internal/` | `Singleton<T>` CRTP, `ImGuiLoader`, `PersistentDataPath`, `PlatformDetection` |

### Cross-cutting concepts

| Concept | Where it lives |
|---|---|
| Engine init/shutdown sequence | [docs/PATTERNS.md#init-order](docs/PATTERNS.md#init-order), [src/Engine.cpp](src/Engine.cpp) |
| Render thread (Renderer2D runs work on its own thread) | [docs/RENDERING.md#threading](docs/RENDERING.md#threading) |
| Job pool (`Jobs::Run`, `ParallelFor`, `JobHandle::Wait`, `WaitEcsReaders`; dev-build wait ledger by waiting thread (`DrainWaits`), run times by job and the pool's busy share (`DrainRuns`), ImGui "Jobs" panel) | [Core/Jobs.h](include/SandCastle/Core/Jobs.h), see [docs/PATTERNS.md#job-pool](docs/PATTERNS.md#job-pool). Pool size: EngineSettings `job_threads` (0 = cores - 2, 1..16). Box2D's solver runs on it during the physics step (`physics_workers`). |
| `WorkerThread` for background tasks | [Core/Worker.h](include/SandCastle/Core/Worker.h) — used by `RenderQueue`; one private thread (long-lived non-ECS work). For ECS reads and per-frame work, use `Jobs`. |
| Dev-build ECS checks (`SC_ECS_CHECKS`: structural ECS changes stop off the main thread or while an `EcsReader` job is live) | [ECS/Entity.h](include/SandCastle/ECS/Entity.h) `CheckMutation`, [src/ECS/EcsChecks.cpp](src/ECS/EcsChecks.cpp), see [docs/PATTERNS.md#ecs-checks-dev-builds](docs/PATTERNS.md#ecs-checks-dev-builds) |
| Signal / Listener pattern | [Core/Signal.h](include/SandCastle/Core/Signal.h), see [docs/PATTERNS.md#signals](docs/PATTERNS.md#signals) |
| Delegate (free + member function wrapper, optional pre-bound args) | [Core/Delegate.h](include/SandCastle/Core/Delegate.h) |
| ECS via EnTT | [ECS/Entity.h](include/SandCastle/ECS/Entity.h) — `Entity::Create`, `Add<T>`, `View<T...>`, `GetFirst<T>`, `CreateSprite`, `CreateAnimatedSprite`. Macro `PointableComponent` for stable pointers. Every storage is created by `Entity::WarmAll()` at `Engine::Launch` (no hand-kept warm list), see [docs/PATTERNS.md#threading](docs/PATTERNS.md#threading). |
| System scheduling, priority, hooks | [ECS/Systems.h](include/SandCastle/ECS/Systems.h), [ECS/System.h](include/SandCastle/ECS/System.h) — `Updt`/`FixedUpdt`/`Event`/`ImGui`/`LateUpdt` bitmask in `GetUsedMethod()` |
| Time + Clock + delta accessors | [Core/Time.h](include/SandCastle/Core/Time.h) — `Time::Delta`, `FixedDelta`, `UnscaledDelta` |
| Localization + lang signal (+ `Assets::SetTextual` for keys added at run time) | [Core/Assets.h](include/SandCastle/Core/Assets.h) `langSignal`, [Core/LangSignal.h](include/SandCastle/Core/LangSignal.h), [Core/Textual.h](include/SandCastle/Core/Textual.h). See [docs/ASSETS.md#localization](docs/ASSETS.md#localization) |
| Number formatting (`Math::FormatCompact`, `ToString`) | [Core/Math.h](include/SandCastle/Core/Math.h) |
| 128-bit integer for big counters | [Core/Int128.h](include/SandCastle/Core/Int128.h) (boost) |
| Smoothed event-rate tracker | [Core/Rate.h](include/SandCastle/Core/Rate.h) (drives `HighrateSound`) |
| Easing curves | [Core/Easing.h](include/SandCastle/Core/Easing.h) — `SineInOut`, `QuadIn/Out/InOut`, `CubicIn/Out/InOut`, `CircIn/Out/InOut`, `ExpoIn/Out/InOut`, `ElasticOut` |
| RNG (seeded, ranged) | [Core/Random.h](include/SandCastle/Core/Random.h) — `Range(min, max)`, `Pick`, `PickAndRemove` |
| Perlin noise | [Core/Noise.h](include/SandCastle/Core/Noise.h) |
| JSON serialization wrapper | [Core/Serialization.h](include/SandCastle/Core/Serialization.h) — `Serialized`, `Serializable` |
| Type-id hash for templated dispatch | [Core/TypeId.h](include/SandCastle/Core/TypeId.h) |
| GPU compute (handles, uploads, dispatches run before drawing, indirect dispatches whose group counts a GPU buffer holds (`ComputeDispatch::Indirect`), async tagged readback, never dropped) | [Render/Compute.h](include/SandCastle/Render/Compute.h), see [docs/RENDERING.md#compute](docs/RENDERING.md#compute) |
| Textures written by compute (`ComputeDispatch::Image` / `Sampler` with a `Texture*`: paint sprites' atlas pages in place, no copy; mipmaps regenerated; a main-thread upload's fence is waited for on the GPU, `glWaitSync`, `Texture::SetFenceWaitOnCpu` for the old CPU wait) and rect readbacks (`Compute::ReadTexture(texture, tag, x, y, w, h)`); test: `Tests/src/TextureComputeTest.h` | [Render/Compute.h](include/SandCastle/Render/Compute.h), see [docs/RENDERING.md](docs/RENDERING.md#textures-written-by-compute) |
| Offscreen layers in compute (`ComputeDispatch::Layer`: a dispatch samples an offscreen layer as the previous frame drew it; `AddOffscreenLayer(name, slot, size)` at a sim grid's size; test: `Tests/src/LayerComputeTest.h`) | [Render/Compute.h](include/SandCastle/Render/Compute.h), see [docs/RENDERING.md](docs/RENDERING.md#offscreen-layers-in-compute) |
| Sim textures in rendering (`Material::SetTexture` on units 16+, `Renderer2D::SetGpuParticleWindTexture`, `Compute::DebugView` ImGui view; sample: `Tests/src/SimTextureTest.h`) | [Render/Material.h](include/SandCastle/Render/Material.h), [src/Render/ComputeDebug.cpp](src/Render/ComputeDebug.cpp), see [docs/RENDERING.md#sim-textures-in-rendering](docs/RENDERING.md#sim-textures-in-rendering) |
| Sprite blend mode per material (`RenderOptions::SetBlend(BlendMode::Additive)`: sprites add their light to their layer and the layers below; drawn after the layer's Alpha batches, no depth written; sample: `Tests/src/AdditiveBlendTest.h`) | [Render/RenderOptions.h](include/SandCastle/Render/RenderOptions.h), see [docs/RENDERING.md](docs/RENDERING.md#blend-mode) |
| Compositor reading the layers below (`Renderer2D::BindLayerBelow`: the frame composited so far, copied before that layer's composite, opt-in per layer; sample: `Tests/src/HeatHazeTest.h`) | [Render/Renderer2D.h](include/SandCastle/Render/Renderer2D.h), see [docs/RENDERING.md](docs/RENDERING.md#reading-the-layers-below) |
| Pixel-art zoom (`Camera::SetPxZoom` snapped, `SnapPxZoom`, `SetPxZoomUnsnapped` for easing, `GetPxZoom`; art layers zoomed out: `Renderer2D::SetArtLayerUnzoom`; sample: `Tests/src/ArtUnzoomTest.h`) | [Render/Camera.h](include/SandCastle/Render/Camera.h), see [docs/RENDERING.md](docs/RENDERING.md#art-layers-zoomed-out) |
| Hot-reload textures, compute shaders and textuals (`.png`, `.comp`, `.textual`; F5 in non-Distrib); Textual keys set at run time (`Assets::SetTextual`) | `Assets::HotReload()`, [Tools/TextureHotReload.h](include/SandCastle/Tools/TextureHotReload.h) |
| Steam Deck detection | [Core/Hardware.h](include/SandCastle/Core/Hardware.h) `Hardware::IsSteamDeck()` |
| Versioning stack (push per release for save migration) | [Core/Versioning.h](include/SandCastle/Core/Versioning.h) |
| Roaming/save folder paths | [Core/Roaming.h](include/SandCastle/Core/Roaming.h) |
| Profiling clocks | [Core/Profiling.h](include/SandCastle/Core/Profiling.h), `START_PROFILING`/`STOP_PROFILING` macros (compiled out unless `SC_PROFILING` defined); `Profiling::GetFrameClocks` (thread-safe frame clocks: main, render work, readback poll, swap, the wait on render); per-system times `Systems::GetProfiles`, state-bound callbacks by owner `Systems::GetStateProfiles`. See [docs/PATTERNS.md#profiling](docs/PATTERNS.md#profiling) |
| Logging macros (`LOG_INFO`/`WARN`/`ERROR`/`TRACE`, `ASSERT_LOG_ERROR`) | [Core/Log.h](include/SandCastle/Core/Log.h) |
| On-screen error count (Debug/Release: red "3 errors, see logfile.txt", `Log::ErrorCount()`; compiled out of Distrib) | [docs/PATTERNS.md#logging](docs/PATTERNS.md#logging) |

### Components added by `Entity::CreateSprite` / `CreateAnimatedSprite`

`CreateSprite` adds: `Transform`, `SpriteRender`. `CreateAnimatedSprite` also adds `Animator`. See [docs/PATTERNS.md#ecs](docs/PATTERNS.md#ecs).

### Default systems pushed by `Engine::Init`

After client-side `Init()` returns, the engine pushes (in this order): `SpriteRenderSystem`, `LineRendererSystem`, `WireRenderSystem`, `AnimationSystem`, `PhysicsSystem` (not when `EngineSettings::physics` is false), `ParticleSystem`, `States`. Client systems pushed *before* `Engine::Init` end up scheduled before these.

### Render layers (concept)

`Layer = unsigned char`. Created by name with `Renderer2D::AddLayer(name, [material])`. Two more flavors: fixed-height layers preserve aspect ratio (`AddArtLayer`: one whose height follows the camera's art resolution, one layer pixel per art pixel; zoomed out, one per world unit, box-downsampled to the screen: `SetArtLayerUnzoom`, see [docs/RENDERING.md](docs/RENDERING.md#art-layers-zoomed-out)); offscreen layers (`AddOffscreenLayer`, window-sized or a fixed size) don't display but feed sampler slots in another layer's shader (e.g. mask, normal map) and compute dispatches (`ComputeDispatch::Layer`). Engine adds a `DebugLayer` automatically. Full table in [docs/RENDERING.md#layers](docs/RENDERING.md#layers).

### Asset types recognised by `Assets`

| File extension | Loaded as | Get with |
|---|---|---|
| `.png`/`.jpg`/etc. + `.texture` JSON | `Texture` + auto-`Sprite`s from spritesheet | `Assets::Get<Texture>("name.png")`, `Assets::Get<Sprite>("name.png_<row>_<col>")` (row 0 = top row) |
| `.anim` (JSON) | `Animation` | `Assets::Get<Animation>("foo.anim")` |
| `.vert` / `.frag` / `.geom` | `Shader` (compiled at boot) | `Assets::Get<Shader>("name.shader")` |
| `.comp` | `ComputeShader` (GLSL 430, compiled at load, hot reloaded) | `Assets::Get<ComputeShader>("name.comp")` |
| `.wav`/`.mp3`/`.flac` | Audio file path registered with `Audio` | `Audio::MakeSound("file.wav", "Channel")` |
| `.textual` (JSON, in `localized/<lang>/textual/`) | `Textual` (per-language) | `Assets::Get<Textual>(key)` |

Details in [docs/ASSETS.md](docs/ASSETS.md).

### Vendored dependencies (under `include/`)

SDL3, glad 0.1.36 (OpenGL 4.6 core loader), glm, EnTT, Box2D v3.1.1, miniaudio, FreeType, Dear ImGui (with SDL3+OpenGL3 backends), nlohmann/json, spdlog, stb (image), PerlinNoise, earcut, boost int128, float16_t, Steamworks SDK (`include/steam/`, opt-in — see Steam module). All ship as headers + prebuilt `.lib` in `vendor/`. See [docs/BUILD.md#vendored](docs/BUILD.md#vendored).

### Preprocessor defines

| Define | Effect | Configs that set it |
|---|---|---|
| `SC_IMGUI` | Enables Dear ImGui integration (`ImGuiLoader`, `System::OnImGui`) | Debug, Release |
| `SC_PROFILING` | Enables `START_PROFILING`/`STOP_PROFILING` macros | Debug, Release |
| `SC_ECS_CHECKS` | Dev-build ECS checks: `Entity::Create/Destroy/DestroyAll/Add/AddGet/Remove` stop off the main thread or while an `EcsReader` job is live, see [docs/PATTERNS.md](docs/PATTERNS.md#ecs-checks-dev-builds) | Debug, Release (engine); each game's Debug, Release |
| `SC_FANCY` | Enables `sys(T)` macro = `Systems::Get<T>()` in [Core/Fancy.h](include/SandCastle/Core/Fancy.h) | client-defined |
| `SANDCASTLE_DISTRIB` | Distrib build flag | Distrib only |
| `SandCastle_NO_LOGGING` | Compiles all `LOG_*`/`ASSERT_LOG_ERROR` macros to no-ops | client-defined |
| `SC_SPRITE_EXPORT_KEEPDATA` | `ShowSpriteExport()`'s "Keep data" checkbox starts checked (KeepData in the exported `.texture`); unchecked when undefined | client-defined |

### Build configurations

`SandCastle.vcxproj` produces a static library. Three configs: `x64-Debug`, `x64-Release`, `x64-Distrib`. Output in `bin/x64-<Config>/`. Details in [docs/BUILD.md](docs/BUILD.md).

---

## Conventions

- Public API lives in `include/SandCastle/<Module>/*.h` only. Anything under `include/SandCastle/Internal/` is engine-private.
- Every public class/method has `/// @brief`. **Read briefs instead of guessing.**
- `String = std::string`, `sptr = std::shared_ptr`, `uptr = std::unique_ptr` — defined in [Core/std_macros.h](include/SandCastle/Core/std_macros.h).
- Engine API uses **degrees** for angles. Convert with `Math::Radians`/`Math::Degrees` when crossing into glm/raw math.
- Y+ is up (sprites, UI, world). `Rect::Bottom()` returns the smaller Y.
- Singletons constructed lazily on first `Instance()`. The Engine destroys them in a fixed order during `Launch()` shutdown — don't manually `Kill()` them.
- The render thread owns OpenGL context. Don't issue GL calls from game logic. Use `Renderer2D::PushQuad`, `Renderer2D::CreateSubTexture`, etc.
- Engine changes add to the API and must keep every game building (madman, girlfriend). A breaking change is the user's decision: ask first.
- 4-space indent. No emojis in code or docs unless explicitly asked.
