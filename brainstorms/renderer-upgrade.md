# Brainstorm: renderer-upgrade

Topic: upgrade the engine's renderer. Started as: Vulkan rendering, compute shaders for GPU work, and a switchable
renderer interface (like Hazel's RendererAPI). Narrowed to: GL 4.3-4.6 + a generic compute tool for GPU simulations (fluids, heat, grids) in any 2D game.
Started 2026-12-05.

## The user's goals (2026-12-05)

- Keep today's render commands and general interface, so madman can move over easily later.
- Faster rendering (dropped 2026-12-05: the renderer is already quite performant).
- Gameplay simulation on the GPU: fluid (air), heat, fire, mainly for girlfriend (physics dropped 2026-12-05).
- A renderer interface so backends can be switched (Hazel-style): later, when Vulkan starts.
- Compatibility: madman is frozen on its own worktree (`C:/dev/SandCastle-madman`, branch `madman`), so it doesn't
  constrain this. girlfriend is the reason for the work. Keeping the same interface is still preferred.

## What the code says (read 2026-12-05)

- OpenGL 3.3 core, GLSL 3.30. No compute shaders, no SSBOs, no image load/store.
- Render code: about 8100 lines in `src/Render/`; 14 source files call GL.
- GL leaks into the public API: 14 public headers include glad or GL types (Renderer2D.h, Shader.h, Texture.h,
  Material.h, RenderTexture.h, Window.h, GpuParticleSystem.h, GpuProfiler.h, IndexBuffer.h, QuadRenderData.h,
  TextureSettings.h, UniformBuffer.h, VertexArray.h, VertexBuffer.h).
- Render thread owns the GL context; game pushes quads into a double-buffered RenderQueue.
- `GpuParticleSystem` already exists (GPU-advanced particles, GL 3.3, no compute).
- `GpuProfiler` exists (GPU time per render phase, non-distrib).
- Games ship their own GLSL 3.30 shaders: girlfriend about 12 (burn, flame_layer, fx_layer, palette_layer...).
- girlfriend's air sim (its brainstorm air-compute, 2026-12-05): CPU grid, about 70 ms a step in the stress test,
  mostly 20 Gauss-Seidel pressure sweeps. Readers: BurnSys at 10 Hz (T, O, speed, plume tops), the physics push
  each step, the particles' wind texture. For now the user tunes its live knobs (no code).

## Decisions

- 2026-12-05: OpenGL 4.6 first (compute shaders, SSBOs, image load/store, DSA). Vulkan later, as a second backend.
  Reason: a compute shader runs the same on the same GPU under GL or Vulkan (the cost is the GPU's arithmetic and
  memory). Vulkan's gains (CPU overhead per call, async compute maybe 10-30% on some GPUs) don't matter for a fluid
  sim's few dozen dispatches. GL 4.6 delivers compute in weeks, Vulkan in months. Vulkan's real reason is the
  future: GL is frozen.
- 2026-12-05 (revised the same day): the handles cleanup (GL out of the existing public headers, behind opaque
  handles) waits for the Vulkan work, with the full backend interface (Hazel-style RendererAPI). Reason (review):
  it's bigger than thought and breaks girlfriend (QuadRenderData::textureID GLuint on the PushQuad hot path;
  girlfriend uses GL ids in WalkSysLimbs, EyesSys; Window.h exposes SDL_GLContext), and it only pays off with a
  second backend. New compute headers are GL-free from day one.
- 2026-12-05: no rigid-body physics on the GPU. Box2D stays on the CPU (job pool). GPU compute targets grid sims:
  air, heat, fire.
- 2026-12-05: GPU results reach gameplay one or two frames late (async readback, never a stall). Fine for BurnSys
  (10 Hz) and the air's push on bodies.
- 2026-12-05: the engine ships a generic compute tool only. girlfriend writes its own air / fire / heat compute
  shaders (no engine fluid solver).
- 2026-12-05: compute API shape: the game creates compute shaders, GPU buffers and storage textures as handles;
  queues dispatches from the main thread each frame (like PushQuad); the render thread runs them in order before
  drawing; async readback, gameplay reads the newest finished copy (with its frame number); sim textures bind
  straight into render materials (flames sample heat / air on the GPU, no CPU round trip).
- 2026-12-05: plain GLSL shaders for now, compiled by the GL driver. Existing 330 shaders keep working in a 4.6
  core context; new ones (compute) use 460. SPIR-V / Vulkan-style bindings are decided when Vulkan starts.
- 2026-12-05: no render speed work and no render measurement task. The renderer stays as it is (the user: already
  quite performant). The upgrade is compute only, plus handles out of the public headers.
- 2026-12-05: macOS is not a target (the user: firmly no). GL 4.6 on Windows, Linux, Steam Deck.
- 2026-12-05: order: GL context upgrade, then the compute tool with readback (girlfriend's payoff), then binding
  sim textures into rendering. (The handles cleanup has moved to the Vulkan work.)
- 2026-12-05: girlfriend WILL move its air sim to the GPU (the user). This overrides the "GPU air not now" in
  girlfriend's air-compute brainstorm; task 5 is a real port request to girlfriend's planner.
- 2026-12-05: GL version floor 4.3 (compute, SSBOs, image load/store, KHR_debug are core there). Ask for 4.6, fall
  back to 4.5 then 4.3; a clear error message below 4.3. Compute shaders written as #version 430. Replaces "require
  4.6" in the first decision.
- 2026-12-05: scope is SandCastle only, a general engine for intense 2D games, not a girlfriend-only engine. The
  compute tool is generic; no girlfriend task or request comes out of this brainstorm (girlfriend's own planner
  decides its port). The girlfriend items below are context only.
- 2026-12-05: BurnSys's per-object burning stays on the CPU. Only the air (with its heat, T) moves to the GPU.
- 2026-12-05: review points 2, 3, 4, 6, 7, 8, 9, 12 are engineering fixes, folded into the tasks (told the user; no
  objection asked for separately).

## Tasks

Rebuilt 2026-12-05 after the critical review; approved by the user and sent to the planner 2026-12-05 (inbox: 2026-12-05-1350-brainstorm-renderer-upgrade.md). The girlfriend request was dropped. In order, engine tasks one
worker at a time:

1. GL context upgrade. Ask for 4.6, fall back to 4.5 then 4.3, a clear error message below 4.3. Regenerate glad
   (stay on glad 0.1.x; core profile; both header copies, include/glad and vendor/glad, plus vendor/glad/src/glad.c,
   built as its own glad.lib project). Debug builds: debug context flag and glDebugMessageCallback on both contexts
   (main thread's shared init context and the render thread's). ImGui's GLSL string 130 -> 410. Existing 330
   shaders keep compiling. Docs: CLAUDE.md, RENDERING.md, BUILD.md say 4.3+. Medium.
   For the user (human.md): a driver smoke test on the Steam Deck and an Intel machine once it lands, before task 2.
2. Compute core. `.comp` shaders as assets (extension, load weight, compile-error type, a ComputeShader asset,
   hot reload), written as #version 430. GPU buffers and storage textures as handles: id made on the main thread,
   GL object created on the render thread in queue order (not CreateGpuParticleSystem's stall-twice pattern).
   CPU -> GPU uploads (write a buffer / texture region), copied into the queue at call time, ring-buffered on the
   render thread (Texture.cpp's PBO code as a pattern); dense upload, no float atomics. Dispatches queued from the
   main thread, run on the render thread before drawing, with memory barriers. Never dropped: a frame Process()
   doesn't draw (minimized, no Camera::main) still runs a compute-only pass with uploads and readbacks. Async
   readback: results tagged with a game-given id (e.g. step + grid revision), snapshots swapped only in Process(),
   stable until the next swap (readers keep pointers for a frame: jobs, the physics push). GpuProfiler compute stamp;
   glObjectLabel names for RenderDoc; shutdown frees compute handles and fences before Renderer2D::Kill. New public
   headers GL-free. Docs: RENDERING.md, MODULES.md, CLAUDE.md. Large.
3. Sim textures into rendering. Material::SetTexture(handle, uniform) on texture units reserved from 16 up (query
   GL_MAX_TEXTURE_IMAGE_UNITS), barrier after compute. SetGpuParticleWindTexture(id, simTexture, rect) so GPU
   particles take wind straight from a sim texture. ImGui debug view of a storage texture. An engine sample scene:
   a GPU diffusion grid with an upload, a readback and a material sampling the result. Docs. Medium.

## Open questions

None.

## Still to raise (most important first)

Review points 2-10 and 12 are folded into the tasks above. Point 11 (fire scope) is decided.

Later, for a Vulkan brainstorm: the handles cleanup and the backend interface go together. Hazel is an educational
engine with a thin RendererAPI layer; take the idea, not the code.
