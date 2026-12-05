# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #51 GL context upgrade (renderer-upgrade task 1)
  Ask for 4.6, fall back to 4.5 then 4.3, clear error below 4.3. Regenerate glad (glad 0.1.x, core profile; both
  header copies include/glad and vendor/glad, plus vendor/glad/src/glad.c, its own glad.lib project). Debug builds:
  debug context flag and glDebugMessageCallback on both contexts (main thread's shared init context and the render
  thread's). ImGui's GLSL string 130 -> 410. Existing 330 shaders keep compiling. Docs (CLAUDE.md, RENDERING.md,
  BUILD.md) say 4.3+. Then human.md: a driver smoke test on the Steam Deck and an Intel machine, before #52.
  Effort: medium · started: [#51 GL context upgrade to 4.3-4.6](#local_11a883b9-70a5-4f54-9474-59e3a9df2366)

## Next up
Renderer upgrade (brainstorm `brainstorms/renderer-upgrade.md`, its Decisions apply). In this order, one engine
worker at a time.
- #52 Compute core (renderer-upgrade task 2)
  `.comp` shaders as assets (extension, load weight, compile-error type, a ComputeShader asset, hot reload). GPU
  buffers and storage textures as handles: id made on the main thread, GL object created on the render thread in
  queue order (not CreateGpuParticleSystem's stall-twice pattern). CPU -> GPU uploads (buffer or texture region),
  copied into the queue at call time, ring-buffered on the render thread (Texture.cpp's PBO code as a pattern);
  dense uploads, no float atomics. Dispatches queued from the main thread, run on the render thread before drawing,
  with memory barriers; never dropped (a frame Process() doesn't draw still runs a compute-only pass with its uploads
  and readbacks). Async readback tagged with a game-given id, snapshots swapped only in Process() and stable until
  the next swap (readers may keep pointers for a frame, from jobs too). GpuProfiler compute stamp; glObjectLabel
  names; shutdown frees compute handles and fences before Renderer2D::Kill. New public headers GL-free. Docs:
  RENDERING.md, MODULES.md, CLAUDE.md. Effort: high
- #53 Sim textures into rendering (renderer-upgrade task 3)
  Material::SetTexture(handle, uniform) on texture units reserved from 16 up (query GL_MAX_TEXTURE_IMAGE_UNITS),
  barrier after compute. SetGpuParticleWindTexture(id, simTexture, rect) so GPU particles read wind straight from a
  sim texture (#46). ImGui debug view of a storage texture. An engine sample scene: a GPU diffusion grid with an
  upload, a readback and a material sampling the result. Docs. Effort: medium

Other requests:
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
Requests from girlfriend (3 Dec). Engine-source items one at a time.
Requests from girlfriend (3-4 Dec). Engine-source items one at a time; madman must never need a change (the user).
- #43 Art layers follow pxZoom below 1; Camera::SnapPxZoom (`2026-12-04-0110-request-girlfriend-art-layers-unzoom.md`,
  `2026-12-04-0111-request-girlfriend-snap-pxzoom.md`)
  Art layers (#37's AddArtLayer) follow the camera's pxZoom (pxStep / pxZoom rows), crisp at pxZoom 2/3. A const
  `Camera::SnapPxZoom(float)` and a documented way to set an unsnapped zoom while easing between steps. Effort: medium
- #45 A compositor can read the layers below it (`2026-12-03-1711-request-girlfriend-compositor-reads-below.md`)
  An art layer's compositor samples the frame composited so far (like BindLayerDepth), for a heat haze. Not urgent.
  Effort: medium
- #47 Texture::UpdateRegion stages only its region; source row stride
  (`2026-12-04-2030-request-girlfriend-updateregion-pbo.md`)
  UpdateRegion orphans and maps a PBO the size of the whole texture on every call and needs the rect's pixels
  contiguous. Size the staging to the region and/or take a source row stride (GL_UNPACK_ROW_LENGTH). Done when many
  small UpdateRegion calls on a big texture (girlfriend's 1024x1024 burn atlas pages) cost about what their bytes do.
  Effort: medium
- #48 DynamicBody contact points (`2026-12-04-2031-request-girlfriend-body-contact-points.md`)
  A getter for a body's touching contacts (other body, normal, points in world or body frame), so girlfriend drops
  b2Body_GetContactData / b2InvTransformPoint (BurnSysShape.cpp, BurnSysSim.cpp). Effort: medium
- #49 GPU particle pools: a per-pool draw order, kept across a ring wrap
  (`2026-12-05-1140-request-girlfriend-particle-draw-order.md`, which replaces `...-particle-ring-order.md`: don't
  build oldest-first only, it makes girlfriend's flames flicker more)
  GpuParticleSystem::Render draws the ring from slot 0, so the order flips for one particle life after each wrap. A
  per-pool option: oldest first ([cursor, capacity) then [0, cursor)) or newest first (descending spawn order, e.g.
  glDrawElements with a reversed index buffer). girlfriend then sets its flames to newest first. Effort: medium
- #50 Engine Ui ignores clicks on an ImGui window (from #42's note)
  Ui::OnEvent isn't gated: a click on an ImGui window still presses a UiBtn underneath. Gate it like #42's InputMap
  (dev builds only). Done when a click on an ImGui window doesn't press a UiBtn underneath. Effort: low
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
