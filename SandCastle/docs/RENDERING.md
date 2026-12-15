# Rendering

The renderer is **threaded**: a dedicated render thread owns the OpenGL context. Game code never issues GL calls — it pushes data via `Renderer2D::PushQuad` / draws lines+wires via system glue, and the render thread consumes the queue, batches, and submits.

## Threading

| Thread | Owns | Allowed to |
|---|---|---|
| Main / game | EnTT registry, game state | Push quads, create textures via `Renderer2D::CreateSubTexture`, change camera, change layers. **Never** issues raw GL. |
| Render | OpenGL context | Run all GL. Driven by `Renderer2D::Process()` called once per frame from `Systems` (and by the [startup loading bar](#startup-loading-bar) during boot). |
| Worker (`WorkerThread`) | One queue at a time | Generic background tasks (e.g. queued in `RenderQueue::thread`). |

Synchronisation:
- `Renderer2D::Wait()` — block calling thread until the render thread is idle. Engine calls this during shutdown.
- Functions named `*Thread` (e.g. `InitThread`, `RenderThread`, `OnWindowResizeThread`) are private and run on the render thread.
- A frame `Process()` doesn't draw (window minimized, unless `Window::SetRenderWhenMinimized(true)`, or no `Camera::main`) drops the quads and GPU particle spawns pushed for it, so code that pushes them every frame needn't check for a minimized window. With `SetRenderWhenMinimized(true)` every pass draws as usual, the sprite pass included (only the software cursor stays off), which is what lets `SaveScreenshot` keep capturing behind a minimized window. A minimized window's own back buffer is a placeholder (160x28 on Windows), so while minimized and asked to render, `Window::Bind` draws the whole frame into an offscreen stand-in at the window's real size (`m_standIn`, render thread), which `SaveScreenshot` reads; the window's size is not shrunk by the minimize (`Window::GetSize` returns the last real size while minimized, and `OnSDLPixelSizeChanged` ignores a minimized window's size, so the camera, the letterbox, the UI and the render targets keep theirs).
- GPU compute ([Compute](#compute)) is recorded on the game's side and run by the render thread first thing in its frame; a frame that isn't drawn still runs it (a compute-only pass), it is never dropped.
- `System::OnImGui()` is called **on the render thread** — every other System hook runs on the main thread. Don't touch ECS state from `OnImGui` without external sync; only do ImGui calls.

## OpenGL version

OpenGL 4.3 core is the floor (compute shaders, SSBOs, image load/store and KHR_debug are core there). `Window::Init`
asks for a 4.6 core context, falls back to 4.5, then 4.3; below that it logs the error, shows an error box ("needs
OpenGL 4.3 or newer... update your graphics driver") and exits. The init context is created second, shares with the
render context and stays current on the main thread. glad loads there first (to check the version), and again on the
render thread in `Renderer2D::InitThread`.

Debug builds (`_DEBUG`) create debug contexts and turn on GL debug output on both (`GLDebug::EnableDebugOutput` in
[Internal/GLDebug.h](../include/SandCastle/Internal/GLDebug.h)): synchronous, notifications skipped, high severity and
GL errors as `LOG_ERROR` (counted by the on-screen error count), the rest as `LOG_WARN`, each message id logged 10 times
at most. Lines read `GL [render context] API error #1282: ...`.

### GL errors in Release

Release and other GPUs (Mesa on the Steam Deck raises errors other drivers don't) have no debug output. The GL error
check (`Renderer2D::SetGlErrorCheck(true)`, or `"gl_error_check": true` in the engine settings; off by default) reads
`glGetError` on the render thread after each phase of the frame: the work queued since the last frame (uploads,
resizes, new layers), each compute command (a dispatch by its label and shader, plus the uploads and the pass's end),
the clear, the sprite batches, the GPU particles, the layers, the post passes, the screenshot capture, ImGui, the
cursor, the swap. Each distinct (error, phase) pair is logged once as an error:
`GL error GL_INVALID_OPERATION (0x502) after compute dispatch 'fire' (shader fire.comp) (logged once; ...)`. Turning
it on first logs, once, what earlier frames left (`after earlier frames, before the GL error check was on`). Label
your dispatches (`ComputeDispatch::Label`) to tell them apart.

Cost: off, one branch a frame (`RenderThread` picks between two instances of `RenderFrame<CheckErrors>`; the
compute pass is a template too, so nothing inside the frame tests the flag). On, each `glGetError` makes the CPU wait
for the driver a little: a dev tool, not for shipping. Distrib compiles it out (the setter does nothing). Test:
`Tests/src/GlErrorCheckTest.h`.

### Driver limits in the log

`Renderer2D::InitThread` logs the GLSL version and the driver's limits after vendor, renderer and version
(`GLDebug::LogLimits`, every build, Distrib too): `GL limits:` then one line each for the max texture size, array
layers, renderbuffer and framebuffer sizes, colour attachments, texture image units per stage, vertex attributes,
uniform blocks, compute work group count and size (x, y, z), invocations, shared memory, image units, SSBO bindings,
block size, SSBO blocks per stage, SSBO offset alignment and atomic counter bindings. Compare two machines' logs to
find a cap that differs.

Shaders: the existing `#version 330 core` shaders compile unchanged in a 4.x core context; compute shaders use
`#version 430`. ImGui's backend uses GLSL `#version 410`.

## Boot sequence (rendering bits)

`Engine::Init` (in [src/Engine.cpp](../src/Engine.cpp)) does:

1. `Window::Init` — create SDL window + GL contexts (see [OpenGL version](#opengl-version)).
2. `Renderer2D::Init` — boot the render thread, make its GL context current, load the GL functions. Nothing to draw with yet: the quad index buffer, scene UBO, white texture, default materials and window layer come with `PostAssetInit`.
3. `LoadingScreen::Begin` — lock the window's size, first frame of the [startup loading bar](#startup-loading-bar).
4. `Audio::Init`.
5. `Assets::Init` — scan asset folder, compile shaders, load textures/sprites/animations/textuals, reporting its progress to the loading bar.
6. `LoadingScreen::Complete` — full bar on screen, window size unlocked.
7. `Audio::PostAssetInit`.
8. `Renderer2D::PostAssetInit` — create the quad index buffer, scene UBO and white texture, pick up the default batch and layer materials from the now-loaded shaders, create the window layer and register its batches (their vertex buffers are allocated on the first quad each receives).
9. `Renderer2D::AddLayer("DebugLayer")` — engine-owned debug layer.
10. `Physics::Instance()`, `Inputs::Instance()`, `Ui::Instance()`.
11. `Systems::Init`.
12. `ImGuiLoader::LoadImGui` (when `SC_IMGUI`).
13. Push default ECS systems: `SpriteRenderSystem`, `LineRendererSystem`, `WireRenderSystem`, `AnimationSystem`, `PhysicsSystem`, `ParticleSystem`, `States`.

Client `Systems::Push<T>()` calls **before** `Engine::Init` are scheduled before these defaults; calls after are scheduled after.

## Startup loading bar

`LoadingScreen` ([Render/LoadingScreen.h](../include/SandCastle/Render/LoadingScreen.h)) keeps the window alive while `Engine::Init` loads the assets, instead of leaving it blank and unresponsive until the first frame (and flagged "Not Responding" by the OS once the load passes ~5 s). It is entirely engine-driven and on by default; the game only sets it through `EngineSettings::loadingScreen` (`enabled`, `backgroundColor`, `barColor`, both colours drawn opaque).

- **Lifetime**: opened by `Engine::Init` right after `Renderer2D::Init`, completed (full bar) right after `Assets::Init`, and closed by the first `Systems::Update`, once `IntegratePending` has started the systems pushed during init and before that frame polls its events. The full bar stays on screen through the rest of the boot and the game's own init until that frame replaces it.
- **Progress**: `Assets::Init` reports it. `LoadAssets` walks the whole folder before loading anything, so the total is known up front. Each file weighs its size plus a fixed per-file cost (an `.mp3` 4× its size, a `.flac` 2×), and each shader program a compile. The constants sit at the top of [src/Core/Assets.cpp](../src/Core/Assets.cpp); only their proportions matter.
- **Pumping**: a report at least 16 ms after the last frame pumps the SDL events (main thread), which is what keeps the window responsive, and queues a frame unless one is still in flight or the window is minimized. Any other report only records the progress. So nothing is pumped between two reports (one long file, such as a big sound decoded whole, holds the bar still), nor from the full bar to the first frame: the rest of the boot, the game's own init and its systems' start run unpumped, and should stay well under the OS's ~5 s. `Complete` waits for the full bar with a loop that keeps pumping, never a plain `Wait`, so a swap stalled on a message to the window can't deadlock the boot.
- **Window**: not resizable from `Begin` to `Complete`, since a window maximized during the load stays maximized through a game locking its size in its own init; its resizing is given back before that init runs. Holding the title bar pauses the load while it's held (Windows runs its move loop inside the pump).
- **Drawing**: `Renderer2D::LoadingFrameThread` on the render thread. It uses scissored `glClear`s straight into the window's framebuffer, since the renderer has no layer, material or buffer before `PostAssetInit`, and leaves the scissor test off. The layout is in art pixels (the logo, an 8px gap, then a 128×8 bar: 1px outline, 1px gap, fill), each as many window pixels as a 360px-tall screen scales into the window's height (fewer if the bar and a 4px margin wouldn't fit its width), the whole block centred. The logo is baked into the engine, no file read: [src/Render/LoadingLogo.h](../src/Render/LoadingLogo.h) holds its RGBA pixels, written by `python tools/bake_loading_logo.py [png]` (default source the madman studio logo, `C:/dev/madman/art/f417hlogo.png`; rerun it after changing the png, then rebuild). It is drawn one scissored clear per run of same-coloured pixels on a row, its alpha blended over `backgroundColor` on the CPU (transparent pixels skipped), so any size or palette works.
- **Input**: when the bar closes, the queued key, text, mouse motion/button/wheel and gamepad button/axis events are dropped, and a key still held is skipped (`LoadingScreen::HoldsBack`, in the poll loop) until it's released: the engine reads no `key.repeat`, so its auto-repeat would arrive as fresh presses. A mouse or gamepad button still held only sends its release, which clicks nothing (a UI element clicks on a release that follows its own press). Window, quit and device events (e.g. `SDL_EVENT_GAMEPAD_ADDED`) are kept, so a close request made while loading is honoured on the first frame, once the systems have started.

## Layers

Defined in [Render/Renderer2D.h](../include/SandCastle/Render/Renderer2D.h). Every quad lives on a `LayerID` (`unsigned char`).

| Method | Purpose |
|---|---|
| `Renderer2D::AddLayer(name)` | Visible layer, full screen, default layer material. |
| `Renderer2D::AddLayer(name, height)` | Visible layer with fixed pixel height (preserves aspect ratio). |
| `Renderer2D::AddArtLayer(name, [material])` | Fixed-height layer at the camera's art resolution: one layer pixel per art pixel. Height = window height * `pxStep` / render-area height (1080p: 360; Steam Deck 1280x800: 400), re-checked by the renderer every frame (`Begin`), so it follows resizes, fullscreen toggles and constraint changes with no resize hook. Window-sized without `pxStep`. Zoomed out (pxZoom below 1) it follows the camera's zoom too: see [Art layers zoomed out](#art-layers-zoomed-out). |
| `Renderer2D::AddLayer(name, material)` | Visible layer with custom layer material (composited at end). |
| `Renderer2D::AddOffscreenLayer(name, samplerIndex, [material])` | Doesn't display. Becomes available as `sampler2D` at `samplerIndex` (1..15) in another layer's shader, and to compute dispatches ([below](#offscreen-layers-in-compute)). Window-sized. |
| `Renderer2D::AddOffscreenLayer(name, samplerIndex, size, [material])` | The same at a fixed size in pixels (floored to even, at least 2 x 2), kept through window resizes: e.g. a sim grid's resolution. It covers what the window shows, stretched to its size: quads land where they would on screen. |
| `Renderer2D::SetLayerSortZ(id, true)` | Z-sort quads on this layer. On by default for every layer; `false` skips the sort. Overlapping quads still need a [minimum z gap](#smallest-safe-z-gap). |
| `Renderer2D::SetLayerScreenSpace(id, vec4Verts)` | Constrain layer to a normalized screen quad (split screen, picture-in-picture). |
| `Renderer2D::SetLayerMaterial(id, material)` | Swap the layer's compositing material at runtime. |
| `Renderer2D::SetLayerHeight(id, height)` | Resize a fixed-height layer (on the render thread; an art layer stops following). |
| `Renderer2D::SetArtLayerUnzoom(id, ArtUnzoom)` | What an art layer does below pxZoom 1: `Smooth` (default), `Sharp` or `Fixed` ([below](#art-layers-zoomed-out)). |
| `Renderer2D::BindLayerDepth(id, slot)` | Every compositor can sample that layer's depth at `slot` (see below). |
| `Renderer2D::BindLayerBelow(id, slot)` | That layer's compositor can sample the frame composited so far, every layer below it, at `slot` (0 stops it): [below](#reading-the-layers-below). |

**Layer order is push order.** Layers cannot be removed once added.

### Art layers zoomed out

The camera's pxZoom is `Camera::zoom * pxStep` (`Camera::GetPxZoom`): 1 = one art pixel per world unit, at the render area's step. Below 1, an art layer at its art rows would have fewer pixels than the world units it shows, and nearest sampling would drop texels. So, unless it is `ArtUnzoom::Fixed` (the old behaviour), an art layer keeps **one layer pixel per world unit**: `art rows / pxZoom` rows (1080p, 360 art rows: 540 at pxZoom 2/3, crisp at 2 screen pixels per layer pixel; 1674 at 0.215). It follows `Camera::zoom` as it is each frame, snapped (`SetPxZoom`) or not (`SetPxZoomUnsnapped`, or `zoom` written directly): an ease reallocates the layer's target on each frame that changes its row count. It grows down to pxZoom 1/8 (8x the art rows, and within 16384 pixels a side); further out it stops growing and drops texels again. Quads on it are snapped to its pixels as at zoom 1 (`DrawQuad` checks their size against exactly one pixel per unit, so the rows' rounding doesn't turn snapping off).

Once the layer is taller than the window (pxZoom below `1 / (render-area height / pxStep)`: 1/3 at 1080p), it has more pixels than the screen:
- `ArtUnzoom::Smooth` (default): before the composites, the renderer box-downsamples it into a window-sized copy (every layer pixel a screen pixel covers, weighted by how much it covers; premultiplied colours average as they are) and the layer's material composites that copy with the same UVs. Thin lines fade instead of vanishing and outlines don't flicker as the camera pans. GPU profile: `art downsample <layer>`. A layer material that reads `textureSize(uTextures[0], 0)` gets the window's size in this case.
- `ArtUnzoom::Sharp`: composited as it is, nearest: crisp, but some rows and columns are skipped on screen.

Only art layers do this: a window-sized layer (`AddLayer`) has one pixel per screen pixel and drops texels below one screen pixel per world unit. Sample: `Tests/src/ArtUnzoomTest.h`.

Each layer draws into its own target. A target is cleared on the layer's first draw of the frame (quad batch, GPU particle pool, line or wire), not every frame, and a layer nothing drew into isn't composited. Offscreen layers and bound depths (`BindLayerDepth`) are sampled by every composite, drawn this frame or not, so one still holding an older frame is cleared right before the composites. Of the layers, only the window is cleared every frame.

A bound depth whose layer nothing drew into reads 1.0 everywhere. A layer compositor that declares `uniform int uLiveDepth;` is handed, on every composite, a bitmask with bit `sampler2DIndex` set for each bound depth whose layer was drawn into this frame, so it can skip sampling the empty ones (`(uLiveDepth & (1 << slot)) != 0`). The renderer owns that uniform: it is never a material property.

### Smallest safe z gap

On a depth-tested layer (the default, `RenderOptions::SetDepthTest`), smaller z is in front, and two overlapping quads need a minimum z gap. With an orthographic camera, `SafeGap` in world units is:

```
step    = (far - near) / ((2^24 - 1) * 2 * Camera::zoom * Camera::GetReduction())
SafeGap = 2 * step
```

With a `pxStep`, `Camera::zoom = pxZoom / pxStep`, so `SafeGap = (far - near) * pxStep / ((2^24 - 1) * pxZoom * reduction)`.

**Example:** planes -400, 400, `pxStep` 360, reduction 1 (1080p):

| pxZoom | One depth step | Safe gap |
|---|---|---|
| 3 | 0.0029 | 0.0057 |
| 1 | 0.0086 | 0.017 |
| 2/3 | 0.013 | 0.026 |
| 0.215 | 0.040 | 0.080 |

A gap of 0.01 is just over one step at pxZoom 1 and under one at 2/3, where the front quad is hidden at some z values and not at others. **Take the gap at the furthest zoom out the game reaches, or simply use whole units**: 1 is safe at any usual zoom and planes.

Why:
- `default.vert` multiplies z, like x and y, by `uCamZoom * uReduction` before the projection (`uCamZoom` is `2 * Camera::zoom`). Zooming out shrinks z gaps too. GPU particles do the same.
- The orthographic projection maps `far - near` onto the depth range 0..1, and a layer's depth buffer stores that in 24 bits (`GL_DEPTH_COMPONENT24`): `2^24 - 1` steps. Wider planes make each step bigger.
- The depth function is OpenGL's default, `GL_LESS`: at an equal stored depth, the quad drawn first stays and the later one is hidden. Z-sorting (`SetLayerSortZ`) draws the far quad first, so the one lost is the one meant to be in front. Quads at exactly the same z are sorted in no particular order, so either can win.
- Under one step, two z values can round to the same depth, depending on where they fall. From one step up they differ in exact maths, but the shader's 32-bit floats can be off by a fraction of a step: the second step is the margin for that.

A material with the depth test off has no minimum gap: draw order decides, so the z-sort alone is enough. The formula is for `default.vert` and shaders that scale z like it. The UI's `ui.vert` ignores the camera's zoom and planes (`z * uReduction * uPpu` goes straight to NDC), and its widgets' whole-unit gaps are far above its step. A perspective camera's depth isn't linear, so the formula doesn't hold there.

### Reading the layers below

`Renderer2D::BindLayerBelow(layer, slot)` lets one layer's compositor read the frame composited so far: every layer composited before it (the layers pushed after it), the window layer's drawing and the clear colour. E.g. a heat haze: bend what's behind the flames. Right before that layer's composite, the renderer blits the target the composites go into (the window, its minimized stand-in, or the post chain's target, for a post-excluded layer the Scene result) into one window-sized copy (`m_belowCopy`, shared by every layer that asks, letterbox scissor ignored) and binds it at `slot` (1..15). Only that layer's composite gets it; a later one sees it still bound but stale.

- Opt-in per layer: a layer that doesn't ask costs nothing. One that asks costs one copy of the whole target each frame it's composited (a layer nothing drew into isn't). GPU profile: `below <layer>`, before `composite <layer>`.
- Sample it by screen pixel, `texture(uTextures[slot], gl_FragCoord.xy / vec2(textureSize(uTextures[slot], 0)))`: right for any layer, a zoomed-out art layer's downsampled copy, a `SetLayerScreenSpace` sub-rect and any window size. For a full-screen layer the layer quad's `vTexCoords` are the same uvs.
- The copy is nearest-filtered and clamped, like layer targets. Write premultiplied colour, as every compositor: `vec4(bent * s, s)` replaces what's below in proportion to `s`.
- Use a slot no offscreen layer or bound depth uses: the copy takes the unit for that composite.

Sample: `Tests/src/HeatHazeTest.h` with `heat_haze.frag`.

Constants in [Renderer2D.h](../include/SandCastle/Render/Renderer2D.h):
- `MAX_TEXTURE_INDEX = 16` — texture units per batch (the GL 3.3 minimum, kept under GL 4.3+).
- `MAX_LAYERS = 32` — visible **and** offscreen layers together, plus the window itself
  at index 0. They live in one vector and one `LayerID` index space, and that id indexes
  `m_batches[MAX_LAYERS]` and `RenderQueue::_queues[2][MAX_LAYERS]`, which is what makes
  32 the hard ceiling.
- `MAX_OFF_LAYERS = 15` — how many of those 32 may be offscreen.

Both are `ASSERT_LOG_ERROR` checks, so overrunning them logs an error (and trips the
assert in a debug build) but still adds the layer — a boot-time error, not a failure.

## Post-processing

`Renderer2D::AddPostProcessMaterial(material, stage)` appends a full-screen pass (see the header for the Scene / Frame stages around the UI). Passes run in order with blending off: each one replaces its target. A pass whose material has a float `uIntensity` at exactly 0 is skipped for the frame, so at zero intensity a pass must leave the image unchanged. That is the pass's off switch (#63): `Renderer2D::Begin` checks each stage once a frame, and a stage whose passes are all at zero is left out. While both stages are, the frame renders exactly as with no chain: the layers composite straight into the window (post-excluded ones too, in their usual order), with no post target clear, no pass and no full-window copy, and the GPU profiler shows no `post` section. So a pass used only now and then (girlfriend's frozen-world palette mode) is added once at start-up at `uIntensity` 0 and costs nothing until it's raised; raising it switches the frame to the post target the next frame (the target is made on first use, then kept, even while off). A Frame stage all at zero: the Scene stage ends on the window and the UI composites on top, unprocessed; a Scene stage all at zero: the UI composites into the post target and the Frame stage runs. Only an intensity set to 0 between `Begin` and the chain (another thread, mid-frame) still runs the stage's last pass once, as the copy that takes the frame to the window. Sample: `Tests/src/PostOffTest.h`.

## Quad batching

Each batch ties a `Material` + a `LayerID` and accumulates up to `MAX_TEXTURE_INDEX` distinct textures. When a quad arrives that breaks the batch (different material, layer, or 17th texture), the current batch is flushed and a new one starts.

Batches are drawn layer by layer and, on a layer, in material id order: first every material with `BlendMode::Alpha`, then the others (`Additive`), see [Blend mode](#blend-mode).

Per-frame flow:

```
Game loop pushes QuadRenderData -> RenderQueue (double-buffered, mutex-light)
LateUpdate finishes -> Renderer2D::Process()
  swap queues
  for each layer (in order):
    if zsort enabled: sort by .pos.z descending
    for each quad: build/extend batches, flush on break
  composite layers via layer materials
  present
```

`QuadRenderData` is hand-tuned to ≤64 bytes ([QuadRenderData.h](../include/SandCastle/Render/QuadRenderData.h)).

## Materials

Created via `Renderer2D::CreateMaterial(shader, isLayer)`. `isLayer=true` flags a material as a per-layer compositor (not a quad shader). Materials own their uniform values via `SetFloat/Int/Vec*/...` so the same shader can serve many materials cheaply.

Quad/sprite shaders read from a shared scene UBO (`SceneBufferData`):
- `mat4 camProjView`
- `float camZoom`, `camAspectRatio`
- `vec2 winSize`, `targetSize`
- `int cropMask`
- `float reduction`

`winSize` and `targetSize` are in the pixels of the target being drawn into. For the window and full-size layers that's the even-floored window and the camera's render area (`GetTargetSize`). A fixed-height layer (`AddLayer(name, height)`, `AddArtLayer`) is stretched over the whole window when composited, so while one is drawn into (`BindLayerTarget` -> `SetSceneSpace`) `winSize` is its own size and `targetSize` the render area scaled by layer pixels per window pixel; the UBO is re-uploaded only when that changes, and set back to the window's before the composites. That's what keeps the quad shaders' letterbox crop (`uCropMask`, comparing `gl_FragCoord` with `0.5 * (uWinSize - uTargetSize)`) on the right rows of a layer shorter than the window (Steam Deck, 16:10). The crop itself is only an early-out: the window's letterbox scissor (`Window::SetLetterbox`) is what cuts the bars.

### Blend mode

`material->GetRenderOptions()->SetBlend(BlendMode::Additive)` makes a quad material's sprites add their colour to their layer instead of covering it: `target.rgb += colour.rgb * colour.a` (colour = texture * tint, straight). E.g. a glow halo that brightens what's behind it. `BlendMode::Alpha` (straight alpha, over) is the default, so nothing changes for a material that doesn't ask. The same choices as `GpuParticleBlend`'s first two.

- **Batching.** The mode is per material, and every material is already its own batch on each layer, so a mode never shares a draw with another. On each layer the renderer draws the Alpha batches first, then the Additive ones (`FlushBatches`), so the light lands on the sprites under it whatever order the materials were created in. Draw calls don't change.
- **Layers.** Additive leaves the target's alpha as it is (`glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE, GL_ZERO, GL_ONE)`). Layer targets hold premultiplied colour and are composited with `ONE, ONE_MINUS_SRC_ALPHA`, so a glow on its own layer adds to the layers below too, on an empty spot as well (alpha 0, colour > 0: pure addition). A layer compositor that divides by alpha, or an offscreen layer read as a mask by its alpha, sees no coverage where only light was added.
- **Depth.** An Additive batch writes no depth (`glDepthMask(GL_FALSE)` for its draw), so it never hides what is drawn after it. With the material's depth test on (the default), Alpha sprites in front of it (smaller z) still hide it; with it off, it adds over the whole layer.
- Only `Renderer2D::Flush` applies it, for that draw, then puts Alpha back: layer composites, post passes, lines, wires and GPU particles keep their own blending. A layer or post-process material ignores it.
- Set it at setup (the render thread reads it); switching it between frames is fine.

Sample: `Tests/src/AdditiveBlendTest.h`.

**Sim textures.** `Material::SetTexture(computeTexture, "uHeat")` makes the material sample a compute storage texture through its own `uniform sampler2D uHeat;` (see [Sim textures in rendering](#sim-textures-in-rendering)).

UBO binding is owned by `Renderer2D` (`m_sceneUniformBinding`). Custom shaders that want this data should call `Shader::BindUniformBlock("Scene", binding)`.

## Render targets

`RenderTarget` is the interface, implemented by `Window` and `RenderTexture`. The active target is set with `Renderer2D::SetRenderTarget(target)`. Switching to a `RenderTexture` lets you render the scene into a texture you can sample later (or hand to a sprite for in-world UI).

## Textures and sub-textures

`Texture` constructors:
- From file path
- From in-memory encoded buffer (`unsigned char*`, size)
- From a region of another texture — **prefer `Renderer2D::CreateSubTexture(source, rect)`** for thread safety.
- Empty `(width, height)` for fonts/atlases that you fill later via `UpdateRegion`.

PBO streaming:
- `texture.SetPBOStreaming(true)` — uses two PBOs round-robined for asynchronous uploads (`UpdateRegion` turns it on by itself).
- `texture.UpdateRegion(x, y, w, h, rgba8Bytes[, srcRowPixels])` — partial upload. It stages only the region: each call orphans its PBO at the region's size (rounded up to a power of two, 4 KiB at least, the whole texture at most), copies the region's `w * h * 4` bytes in, and uploads from there, so many small calls on a big texture cost about what their bytes do (plus one fence and flush per call). `srcRowPixels` is the source's row length in pixels: point `rgba8Bytes` at a sub-rect's first pixel of a bigger CPU image and pass that image's width, and the rows are packed while copying into the PBO (no repacking buffer of your own). 0 (the default) means `w`. With `useMipmaps` on, every call regenerates the whole mip chain: turn mipmaps off on textures you update often (atlas pages). Bench: `Tests/src/UpdateRegionBench.h`.

Storage is sized RGBA8, so compute dispatches can write a Texture in place (`ComputeDispatch::Image` with a `Texture*`, see [Textures written by compute](#textures-written-by-compute)).

Get pixels back on the CPU only if `TextureImportSettings::keepData = true`: `GetPixels()` is then the RGBA8 image (`size.x * size.y * 4` bytes, rows bottom up: `Assets` loads with `stbi_set_flip_vertically_on_load(true)`, so row 0 is the image's bottom row), and `nullptr` otherwise (also for empty, region and render textures).

Ownership: a `Texture` owns its CPU pixels (freed by its destructor) but not its GL texture, which copies share (a copy keeps the same GL id and deep-copies the kept pixels; a move hands over both). `Destroy()` frees the GL texture, the PBOs and the pixels, so it kills the GL id of every copy too. `Reload()` (hot reload) frees and reloads the pixels and replaces the GL id, re-reading `keepData` from the new settings.

## Sprites and animations

`Sprite` = texture + atlas rect + normalized origin (`orgX/orgY`, in `numeric::float16_t`). Origin (0,0) is centered.

`Animation` (struct) is a `Serializable` loaded from `.anim` JSON files. Each `Keyframe` has a `Sprite*`, a `timeToNext`, and an optional `sendSignal` flag. `Animator` plays states by name with optional transitions on completion.

## Lines and wires

| Helper | Use when |
|---|---|
| `LineRenderer` | Variable-width polylines, configurable end caps (round/flat). |
| `WireRender` | 1-pixel-width quick lines (e.g. collider debug). |

Both are component types; the matching engine systems (`LineRendererSystem`/`WireRenderSystem`) submit them. **Z-ordering is not guaranteed** between lines/wires and quads on the same layer — put debug lines on a dedicated layer if precise ordering matters.

## Particles

`ParticleSystem` (engine, pushed by `Engine::Init`) spawns and updates `Particle` entities. Two ways to use it, both available at the same time:

1. **Imperative** — `Make(p1, p2, ...)` / `MakeWithSprite(sprite, p1, p2, ...)` build a Bezier trajectory from `p1` to `p2` and tween a single sprite along it. Good for one-off shots.
2. **Component-driven** — `MakeEmitter(pos)` returns an `EmitterHandle` you configure with a fluent chain. The system bursts particles every frame based on the emitter's rules. Good for sustained effects, randomized look, persistent sources.

A particle dies automatically when its parametric `t` reaches `1.0`.

### Setup

- `SetDefaultSprite(sprite)` once during system init — without it, `Make()` and emitters without an explicit `UseSprite` produce nothing.
- `SetLimit(n)` caps live particles (default `1000`). **Spawns above the limit are silently dropped**, including emitter bursts — bump the limit for bursty effects, or check `GetCount()` if you need to gate the call yourself.
- `Activate(false)` destroys every live particle and resets every emitter's timer until re-enabled.

### Imperative API — key parameters on `Make()` / `MakeWithSprite()`

- `speed` — t-rate multiplier. `1.0` ≈ 1 second to traverse `p1→p2`. Higher = faster = shorter lifetime.
- `traj` — `ParticleTraj` shape:

  | Value | Feel |
  |---|---|
  | `Straight` | constant velocity |
  | `CubicOut` | snappy decel — fast start, slow finish |
  | `CubicIn` | slow start, fast finish |
  | `CubicInOut` | smooth ease in and out |

- `curveIntensity` — Bezier control-point offset (default `0.3`). `0` collapses to a straight line.
- `fade` — signed alpha ramp as a fraction of lifetime: positive fades out over the final portion, negative fades in over the initial portion, `0` = no fade.
- `easing` — optional `double(double)` curve applied to `t` before sampling the trajectory (helpers in [Core/Easing.h](../include/SandCastle/Core/Easing.h)).
- `color`, `scale` — tint and size override on the sprite.

### Emitter API — `MakeEmitter(pos)` / `EmitterHandle`

`MakeEmitter(pos)` creates an entity with `Transform + ParticleEmitter` and returns an `EmitterHandle`. The handle stores **only the entity** — every chained setter re-resolves the component, so storing the handle as a class member is safe across frames and EnTT relocations (no `PointableComponent` needed).

The whole chain is dot-style; `operator->` and `operator*` exist for read access to the component, but every fluent setter (`UseSprite`, `Trajectory`, `Curve`, `Distance`, `Angle`, `Lifetime`, `Scale`, `Spin`, `Fade`, `Tint`, `EasingFn`, `SpawnArea`/`NoSpawnArea`, `OnParticleDestroy`, `BurstRate`, `CountPerBurst`, `Bursts`, `Play`/`Pause`, `BurstOnce`, `DestroyWhenDone`) is mirrored on `EmitterHandle` and returns `EmitterHandle&`.

| Group | Setters | Notes |
|---|---|---|
| Visual | `UseSprite(Sprite*)` / `UseSprite({s0, s1, ...})` / `UseSprite(std::vector<Sprite*>)`, `OnLayer(LayerID)`, `WithMaterial(MaterialID)` | Falls back to `ParticleSystem::GetDefaultSprite()` / `SpriteRender::defaultLayer` / `0` if unset. List form: uniform random sprite per particle — supersedes the single sprite; entries must be non-null. |
| Trajectory | `Trajectory(ParticleTraj)`, `Curve(min,max)` / `Curve(v)` / `Curve({-0.5f, 0.5f})` / `Curve(std::vector<float>)`, `CurveBothSides(bool)` | Range form: random in `[min,max]`. List form: discrete pick — supersedes range and `curveBothSides`. |
| Travel | `Distance(min,max)` / `Distance(v)`, `Angle(min,max)` / `Angle(v)`, `Lifetime(min,max)` / `Lifetime(v)`, `Scale(min,max)` / `Scale(v)`, `Spin(min,max)` / `Spin(v)`, `SpinBothSides(bool)` | Angle is in degrees, `0°` points up, clockwise. Spin is degrees/second sampled per particle; with `SpinBothSides` (default true) the sample is randomly sign-flipped, so `Spin(720, 1080)` spins fast in both directions with no slow spinners. Non-zero spin also randomizes the initial angle in `[0, 360)`. |
| Look | `Fade(f)`, `Tint(c)` / `Tint(a, b)` / `Tint({ {color, weight}, ... })`, `EasingFn(fn)` | `Tint(a, b)` lerps per-particle through `[a, b]` component-wise. List form: weighted random pick — weights are relative, plain `Color` entries default to weight 1, supersedes the gradient. |
| Spawn area | `SpawnArea(w, h)` / `SpawnArea(Rect)` / `NoSpawnArea()` | Each particle picks its own uniform random point in the box (one burst scatters across the whole area). `(w,h)` centers the box on the emitter; `Rect` is an arbitrary offset box relative to the emitter position. Default = point emission. |
| Events | `OnParticleDestroy(std::function<void(const ParticleSignal&)>)` | Fires once per particle with a `ParticleSignal` (`.position` = final world position; struct so it can grow without breaking the signature), just before it dies at end of life. The functor is copied once into a ref-counted runtime table in `ParticleSystem` (not per particle — particles hold a small id), so it keeps firing for in-flight particles even after the emitter is destroyed, and is freed when the last referencing particle dies. Also works with the temporary-spec `Burst(pos, spec)` overload. |
| Scheduling | `BurstRate(min,max)` / `BurstRate(v)` (bursts per second), `CountPerBurst(min,max)` / `CountPerBurst(v)`, `Bursts(n)`, `Play()` / `Pause()`, `BurstOnce()`, `DestroyWhenDone(bool=true)` | First burst fires on the next `Update()` with no warm-up. Rate `<= 0` idles the emitter without flipping `playing`. `Bursts(-1)` = infinite (default). `BurstOnce()` fires immediately regardless of timer. |

`Burst(pos, spec)` fires one burst from a temporary `ParticleEmitter` value without creating an entity — handy when the source isn't long-lived.

### Patterns

**Confetti emitter** (sustained, dot-chain):

```cpp
sys(ParticleSystem)->MakeEmitter({x, y, 0.f})
    .UseSprite(Assets::Get<Sprite>("square.png_0_0"))
    .Tint(Palette::Green1, Palette::Green2)
    .Distance(40.f, 80.f)
    .Angle(0.f, 360.f)
    .CountPerBurst(8, 12)
    .Lifetime(0.6f, 1.0f)
    .BurstRate(10.f)
    .Curve({ -2.5f, 2.5f })
    .Fade(0.4f)
    .Scale(1.5f, 2.5f);
```

**One-shot burst** (no persistent entity left behind):

```cpp
sys(ParticleSystem)->MakeEmitter(pos)
    .UseSprite(spark)
    .CountPerBurst(20)
    .Distance(30.f, 60.f)
    .Lifetime(0.4f, 0.7f)
    .Trajectory(ParticleTraj::CubicOut)
    .Fade(0.5f)
    .Bursts(1)
    .DestroyWhenDone();
```

**Radial burst (imperative form)** — equivalent loop if you don't want an emitter entity:

```cpp
auto* ps = Systems::Get<ParticleSystem>();
for (int i = 0; i < count; ++i)
{
    float angle = Random::Range(0.f, 360.f);
    float dist  = Random::Range(20.f, 60.f);
    Vec2f end   = origin + Math::AngleToVec(angle) * dist;
    ps->MakeWithSprite(spark, origin, end,
        Random::Range(2.f, 4.f), Color::White,
        ParticleTraj::CubicOut, 0.3f, 0.5f);
}
```

**Trail** — one particle per frame behind a moving entity, drifting backward:

```cpp
Vec3f tip  = entity.gtr()->GetPosition();
Vec3f back = tip - Vec3f(velocity.x, velocity.y, 0.f) * 0.04f;
Systems::Get<ParticleSystem>()->Make(tip, back,
    1.5f, Color::White, ParticleTraj::Straight, 0.f, 0.3f);
```

For bursty effects, raise `SetLimit` once at startup rather than per-spawn — silently dropped particles are the most common surprise.

### GPU particle pools

`Renderer2D::CreateGpuParticleSystem` makes a GPU-resident pool ([GpuParticleSystem.h](../include/SandCastle/Render/GpuParticleSystem.h)), separate from the `ParticleSystem` above: no entities, simulated by transform feedback. A frame where no time passes skips the update, and a pool is skipped (no update, no draw, its layer left alone) once every particle it spawned has died, until its next spawn.

**Live span.** The update and the draw cover only the pool's live span, not its capacity, so a pool costs about its live count (#72: an idle-ish pool of a big capacity no longer costs as much as a full one, which matters on weak GPUs such as the Steam Deck's). Spawns are written into the ring in order, so the live particles all lie between the oldest spawn that may still be alive and the cursor. The render thread keeps each frame's spawns as a batch (slot count, the clock time its longest-lived particle dies) and, each frame before the new spawns join, drops the oldest batches that are dead (with the same float-rounding margin as the idle check) and the ones newer spawns have wrapped over. The span is the remaining batches' slots ending at the cursor, at most the capacity. With one life for all particles it is the live count; with mixed lives it is the slots spawned since the oldest live one (a short-lived stream behind one long-lived spark costs the stream's slots over that spark's life). The update runs one transform feedback per range (`glBindBufferRange` at the range's slots in the back buffer, so each slot keeps its place); slots outside the span are not copied, and nothing reads them before a spawn writes them again. A span that wraps past the end is drawn as two ranges in slot order (low slots first), exactly the order the whole-buffer draw used, so overlapping particles blend as before: same particles, same picture. `GpuParticleSystem::SetLiveSpan(false)` (any thread) goes back to covering the whole capacity, for measuring (`Tests/src/WeakGpuBench.h`); switch it while no pool is live for an exact comparison (a slot dropped from the span holds a dead particle in both buffers only once two updates passed after its death, which a frame of more than 50 ms can miss). The draw is per slot of the span: an instanced quad each (below).

**Instanced quads (#73).** The draw is one `glDrawArraysInstancedBaseInstance(GL_TRIANGLE_STRIP, 0, 4, count, first)` per span range: one instance per slot, 4 vertices each, no geometry shader (geometry shaders are slow on AMD GPUs such as the Steam Deck's). The pool's buffers have a second VAO per buffer with the same 5-vec4 layout at divisor 1, so the vertex shader reads its slot's state as instanced attributes (the base instance is the range's first slot); `gl_VertexID` picks the corner. It runs the same maths as the old geometry shader (size easing, rotation, jitter, colour lerp, atlas UVs, the `reduction * camZoom` world scale) with the corners in the same strip order and added in the same order, so it's the same picture. A dead or empty slot puts its 4 vertices on one point outside the clip volume: nothing is rasterized. Instances are drawn in order, each strip whole, so overlapping particles blend in slot order as before. Cost: 4 vertex shader runs per slot of the span instead of 1 plus a geometry shader run; the update pass is unchanged. `GpuParticleSystem::SetGeometryShader(true)` (any thread) draws through the old geometry shader instead, for measuring (`Tests/src/WeakGpuBench.h`: "span gs" vs "span inst"); its program is compiled the first frame the switch is on, and the switch costs one relaxed atomic load per pool per frame.

**Wind.** `Renderer2D::SetGpuParticleWind(id, worldRect, velocities, width, height)` gives a pool a 2D velocity texture: `width*height` RG float pairs in world units/s, bottom row first (row 0 is the rect's lowest Y), covering `worldRect` (a `Rect`, Y+ up). Each update step a particle inside the rect moves by the texture's velocity there times the pool's wind factor (`GpuParticleSystemDesc::windFactor`, `SetGpuParticleWindFactor`, default 1), on top of its own velocity: the wind carries it, its velocity (and so drag, gravity and jitter's direction) is left alone. Outside the rect a particle gets no wind (no clamp to the edge: a grid that should reach everywhere is given a rect that covers everywhere). Texel (x, y) is the velocity at the centre of cell (x, y); between centres it is filtered linearly, so particles glide across cells instead of stepping, and in the half cell along the rect's edges they get the edge cell's value. `ClearGpuParticleWind` removes it.
- Threading: the call (main thread, any rate, e.g. each air tick) copies the data into the pool's back slot. `Process` swaps a pending one to the front while the render thread is idle (with the spawn queues), and the render thread uploads it before the pool's next update. The latest call before a drawn frame wins; a frame that isn't drawn keeps it for the next. The two vectors are swapped, not copied, so a same-size update every tick doesn't allocate once warm.
- Format: `GL_RG16F`, linear, clamp to edge. Half floats keep about 3 significant digits over +-65504, plenty for cosmetic wind, at half `RG32F`'s memory and fetch size, and they're filterable on every GL 4.3 driver. A same-size update is a `glTexSubImage2D`.
- Cost: a pool with wind runs a second update program, the same source with `SC_WIND` defined (compiled once, the first time a pool with wind updates), with one texture fetch per particle per step. A pool without wind runs the original program, unchanged: no extra uniform, branch or fetch.
- Each pool keeps its own texture: several pools riding one air grid each get the grid (a coarse grid is a few KB per upload).
- From a GPU sim: `Renderer2D::SetGpuParticleWindTexture(id, computeTexture, worldRect)` reads the wind straight from a [compute](#compute) storage texture (R and G = velocity in world units/s, same rect and texel rules), with no CPU round trip and no upload: the update binds the compute texture in place of the pool's own (which is freed). The frame's compute pass runs before the particles update and ends with a barrier, so they ride what this frame's dispatches wrote. Create it with `ComputeFilter::Linear` to glide between cells as above (`Nearest` steps). Any format with R and G works (`RG16F` is the natural one). A destroyed texture gives no wind. `SetGpuParticleWind` and `SetGpuParticleWindTexture` replace each other; `ClearGpuParticleWind` clears either. Applied at the next drawn frame, like `SetGpuParticleWind`.

## Compute

GPU compute for game simulations (grids: air, heat, fire...), in [Compute.h](../include/SandCastle/Render/Compute.h) and [ComputeShader.h](../include/SandCastle/Render/ComputeShader.h). Both headers are GL-free. The engine ships the tool only: games write their own `.comp` shaders.

**Shaders.** A `.comp` file in the asset folder (plain GLSL, `#version 430`, one `layout(local_size_x = ..., local_size_y = ...) in;`) is a `ComputeShader`, compiled when Assets loads it (on the main thread's shared context, like the other shaders; weighed as one program compile on the loading bar): `Assets::Get<ComputeShader>("name.comp")`, `Assets::HasComputeShader`. A compile error is logged with type `compute`; the shader stays `!IsCompiled()` and its dispatches are skipped (one error logged). F5 (`Assets::HotReload`) recompiles every `.comp`: a new program replaces the old in queue order (the next compute pass), a broken one is logged and the old keeps running. Resources bind by `layout(binding = N)` in the GLSL.

**Handles.** `Compute::CreateBuffer(bytes, name)` (an SSBO, zeroed) and `Compute::CreateTexture(w, h, ComputeFormat, name, ComputeFilter)` (immutable storage, zeroed, clamp to edge) return a handle at once: the id is made on the calling thread, the GL object is created by the render thread in queue order, so uploads and dispatches recorded right after it just work. No stall, no wait. `Compute::Destroy` frees it in queue order and resets the handle. `name` labels the GL object (`glObjectLabel`) for RenderDoc; the staging and readback buffers are labelled too, programs carry their asset name.

Formats: `R32F`, `RG32F`, `RGBA32F`, `R16F`, `RG16F`, `RGBA16F`, `R32I`, `R32UI`, `RGBA8`. CPU-side data (uploads and readbacks) is tightly packed, row 0 = the bottom row, in the format's client type: float32 per channel for every float format (16F ones are converted by GL), int32 / uint32 for the integer ones, 4 bytes for RGBA8 (`Compute::TexelBytes`).

**Commands.** Everything else is a command, recorded on the calling thread (any thread; under one mutex), run by the render thread in the order recorded:
- `WriteBuffer(buffer, data, bytes, offset)`, `WriteTexture(texture, texels[, x, y, w, h])`: dense uploads, copied into the frame's staging bytes at call time. The render thread copies a frame's uploads into one slot of a 3-slot staging ring (Texture.cpp's PBO pattern): a slot whose fence has signalled is reused unsynchronized, else it gets fresh storage (orphaned), so the CPU never waits; then `glCopyBufferSubData` / `glTexSubImage2D` from it.
- `Dispatch(ComputeDispatch(shader).Threads(w, h).Buffer(0, b).Image(0, t, access).Sampler(1, t2).Set("uDt", dt))`: copied at call time. `Threads` rounds up to the shader's local size (guard the edges in the GLSL), `Groups` is exact. Uniforms are set by name (locations cached per shader; a missing one is warned about once). A dispatch whose shader isn't compiled or whose resource is gone is skipped. No float atomics are offered: write dense results.
- `Dispatch(ComputeDispatch(shader).Indirect(args, offset).Buffer(0, b)...)`: an indirect dispatch, its work group counts read on the GPU from a compute buffer when it runs ([below](#indirect-dispatches)).
- `ReadBuffer(buffer, tag, offset, bytes)`, `ReadTexture(texture, tag[, x, y, w, h])`: async readback (below), of a buffer's range, a whole texture or a rect of it.

**Barriers.** After each dispatch: `glMemoryBarrier` for SSBO, image, texture fetch, uniform and command reads (`ComputeDispatch::NoBarrier()` skips it, for independent dispatches). Before an upload or a readback that follows a dispatch: buffer update, texture update and pixel buffer bits. At the end of a pass that dispatched: `GL_ALL_BARRIER_BITS`, so the frame's drawing (and sim textures sampled by materials and GPU particles, [below](#sim-textures-in-rendering)) sees the results. The pass leaves GL as the renderer expects it: no pixel buffer bound, sampler units it used unbound, unit 0 active, pack/unpack alignment restored.

**When it runs.** `Renderer2D::Process` hands the recorded commands to the render thread while it's idle (`ComputeRuntime::Swap`, [src/Render/ComputeRuntime.h](../src/Render/ComputeRuntime.h), engine-private) and the render thread runs them first thing in its frame, before `Begin` and any drawing. Never dropped: a frame `Process` doesn't draw (minimized, no `Camera::main`) waits for the render thread and queues a compute-only pass (`ComputeOnlyThread`: the pass, then a `glFlush`) when there is anything to run, readbacks in flight or results to publish; with no compute in use it does exactly what it did before (no wait). `Compute::GetFrame()` numbers the passes: what is recorded now runs in pass `GetFrame()`.

**Readback.** A readback copies into a pooled PBO (`glCopyBufferSubData` for a buffer, `glGetTexImage` for a whole texture, `glReadPixels` through a read framebuffer for a texture's rect) and puts a fence after it. The render thread polls the fences without waiting (`glClientWaitSync` with a zero timeout) at the start of each pass and again at the end of its frame, after drawing, when the frame's copies are usually done; a finished one is mapped and copied into a per-handle landing snapshot. `Process` publishes the landing snapshots while the render thread is idle (a swap of two vectors, no copy) and that is the only moment `Compute::GetReadback(handle)` changes: the `ComputeReadback` (data, bytes, the game's `tag`, the pass `frame`, a texture's size and format) and its data stay valid until the next `Process`, so readers, jobs included, may hold the pointer for the rest of the frame. Typical latency: recorded in frame N, readable from frame N + 2 (`GetFrame() - frame` = 2, 3 when the GPU lags). Several readbacks of one handle: the newest finished wins (one snapshot per handle, rects included: to read several rows apart in one frame, read the rect that covers them, or keep them in one place in the texture).

**Rect readbacks.** `ReadTexture(texture, tag, x, y, w, h)` reads only that rect (x / y from the bottom-left texel): the PBO, the copy and the snapshot are the rect's bytes, `w * h * TexelBytes`, tightly packed, the rect's bottom row first. `ComputeReadback::x` / `y` / `width` / `height` say which rect it is (0, 0 and the texture's size for a whole one). A rect outside the texture is refused (logged, nothing queued). How: the texture is attached to an engine read framebuffer and `glReadPixels` copies the rect into the PBO (on GL 4.3; `glGetTextureSubImage` is 4.5); every compute format is colour-renderable, integer ones are read as integers, 16F ones converted to floats. The read framebuffer binding is restored. Use it when a game only needs a few rows or a corner of a big results texture. A destroyed handle's pending readbacks are cancelled and its snapshot goes at the next `Process`. Never a stall.

**Profiling and shutdown.** The pass is the `compute` section of the GPU profile (stamped only on frames that ran compute). To see several sims' costs apart, label their dispatches: `ComputeDispatch(shader)...Label("air")` puts that dispatch in a `compute air` section, timed by a pair of GL timestamps around it (a GpuProfiler span, see [Stats](#stats)); dispatches of one label in a frame are summed, and consecutive ones share one pair. The labelled sections follow `compute` in the profile, marked `Section::within`: they're part of it, and `compute` stays the whole pass. An unlabelled dispatch costs nothing more; a frame's span queries are made on its first labelled dispatch. Compute-only passes (frames not drawn) aren't profiled, and Distrib builds don't measure. `Engine::Launch`'s shutdown calls `ComputeRuntime::Shutdown` before `Renderer2D::Kill`: the render thread deletes every buffer, texture, PBO, staging buffer, fence and compute program; later `Compute` calls do nothing.

**Indirect dispatches.** `ComputeDispatch::Indirect(buffer, offset)` takes the work group counts from a compute buffer at byte `offset`, three uint32 (x, y, z), read by the GPU when the dispatch runs (`glDispatchComputeIndirect` on `GL_DISPATCH_INDIRECT_BUFFER`). For work only the GPU can size: a liquid's live particle count, a compaction's survivors. An earlier dispatch of the same frame writes the counts (`args[0] = (count + 63) / 64; args[1] = 1; args[2] = 1;` in a `buffer Args { uint args[]; }`), the indirect one runs on them: no readback, no stall. The shader's local size is not applied (the buffer holds groups, not threads), and counts of 0 run nothing. Replaces `Groups` / `Threads` (the last one set wins); the argument buffer may also be bound to the dispatch (`Buffer`), e.g. to read the live count it sizes. Checked at `Compute::Dispatch`: an offset not a multiple of 4, a buffer smaller than offset + 12 bytes, or a handle that doesn't exist is an error (logged, nothing recorded); a buffer destroyed before the dispatch runs skips it, as for a bound resource. Barrier: `glMemoryBarrier(GL_COMMAND_BARRIER_BIT)` right before each indirect dispatch, so the writer's stores are visible to the command read even when the writer used `NoBarrier` (every dispatch's own barrier has the command bit too); an upload (`WriteBuffer`) needs nothing more. `GL_DISPATCH_INDIRECT_BUFFER` is unbound after it. Labels and the GPU profiler work as for any dispatch (the span is around the dispatch, barrier included). Counts past `GL_MAX_COMPUTE_WORK_GROUP_COUNT` are undefined: clamp them in the writer. Test: `Tests/src/IndirectDispatchTest.h` (below).

Test: `Tests/src/ComputeTest.h` (windowed, closes by itself). Textures written by compute and rect readbacks: `Tests/src/TextureComputeTest.h` (below).

### Indirect dispatches

Test: `Tests/src/IndirectDispatchTest.h` (windowed, closes by itself; shaders `indirect_count.comp`, `indirect_work.comp`): each step a dispatch picks a live count on the GPU (0 every 10th step) and writes its group counts at byte offset 16 of an argument buffer, an indirect dispatch labelled `liquid` runs on them (invocations counted, live entries written); a second writer with `NoBarrier` writes a 2D count into another buffer, an indirect dispatch runs on it; everything is read back and checked per step tag (invocations = groups x 64, entries, the argument bytes around the offset); a too small buffer, an unaligned offset and an invalid handle are refused with one error each; the GPU profile lists `compute liquid`.

### Textures written by compute

A dispatch can bind an engine `Texture` (a sprite's atlas page, a loaded image, an empty `Texture(w, h)`), in place: `ComputeDispatch::Image(unit, texture, access)` (an `layout(rgba8) uniform image2D`, imageLoad / imageStore) or `ComputeDispatch::Sampler(unit, texture)` (a `sampler2D`, the texture's own filter and wrapping). No copy: the dispatch writes the GL texture the sprite batcher binds, so a game paints its sprites on the GPU (a burning object's pixels on its atlas page) and its quads draw the result the same frame.
- **Format.** `Texture`'s storage is sized `GL_RGBA8` (`glTexImage2D` with `GL_RGBA8`, not the unsized `GL_RGBA`, which image load/store doesn't accept), for loaded, empty, white and sub-textures alike. It's mutable storage, which `glBindImageTexture` takes as long as the texture is complete. Values are 0..1 RGBA; texel (x, y) is the texture's GL row y: `UpdateRegion`'s y, `GetPixels`' row y (row 0 = the image's bottom row for loaded images, which `Assets` flips).
- **Mipmaps.** A dispatch that writes a Texture with `useMipmaps` (access Write or ReadWrite) regenerates its whole chain after it ran (a barrier, then `glGenerateMipmap`), as `UpdateRegion` does: turn mipmaps off on a page painted every frame (atlas pages usually have them off). An empty mipmapped `Texture(w, h)` now gets its chain at creation, so it's complete (sampled or bound) before its first update.
- **Barriers.** After the dispatch, the usual barrier (image access and texture fetch bits among them). The compute pass runs before anything draws and ends with `glMemoryBarrier(GL_ALL_BARRIER_BITS)`, so the frame's sprites fetch what it wrote. Nothing more is needed on the drawing side.
- **Uploads on the main thread.** `Texture`s live on the GL context they were made on (the main thread's, shared). Before binding one, the render thread waits on the Texture's pending upload fence (`UpdateRegion`, creation), as `Texture::Bind` does: an `UpdateRegion` done before the dispatch is recorded lands before it runs. The wait is on the GPU (`glWaitSync`, #72): the render thread queues it and goes on recording, and the GPU starts the dispatch once the upload is done. `SignalReady` flushes the fence on the main context, which `glWaitSync` needs across shared contexts; the fence is deleted right after (GL keeps it while the wait is on it). Before #72 the render thread blocked on the CPU (`glClientWaitSync`, no timeout), so on a slow GPU it sat idle until the upload had finished instead of preparing the frame. `Texture::SetFenceWaitOnCpu(true)` (any thread) brings that back, for measuring (`Tests/src/WeakGpuBench.h`). `Texture::Reload`, `Destroy` and `SetWrapping` still wait on the CPU (rare, and they change or delete the GL texture). The other way round (a dispatch, then an `UpdateRegion` of the same texels) isn't ordered: don't write the same texels from both sides in one frame.
- **Lifetime.** The dispatch keeps the `Texture*` and reads its GL id when it runs (a hot reload replaces it): the Texture must live until then (the next frame). A null Texture or one without a GL id is refused when recorded (logged); one whose GL texture was destroyed since is skipped when it runs (logged once).
- **Engine side.** `ComputeRuntime` is a friend of `Texture` (its fence wait and import settings), [src/Render/Compute.cpp](../src/Render/Compute.cpp) `RunDispatch`.

Bench (#72, #73): `Tests/src/WeakGpuBench.h` (windowed, about a minute and a half, closes by itself; run it in Release) measures both weak-GPU fixes before and after in one run and logs a table (`WeakGpuBench` lines in logfile.txt): a 2048 x 2048 Texture uploaded each frame and sampled by a dispatch (`bench_texture.comp`, label `bench texture`) with the fence wait on the CPU, then on the GPU (the render thread's work time, `Profiling::GetFrameClocks().renderWorkMs`, holds the blocking wait); then a 262144-slot GPU particle pool at about 1k, 16k and 64k live particles and with mixed lives, each with the whole capacity through the geometry shader, the live span through the geometry shader, and the live span as instanced quads (GPU time of `particles bench`).

Test: `Tests/src/TextureComputeTest.h` (windowed, closes by itself): an empty 64 x 64 page (nearest, no mipmaps) filled blue by `UpdateRegion`, painted in a rect by a dispatch each step (`texture_paint.comp`, ReadWrite: the rest loaded and stored back) and drawn by a quad; a mipmapped twin painted all over; both sampled into compute textures (`texture_sample.comp`, the twin at level 1), of which only a 40 x 6 rect is read back each step and checked texel by texel; rect readbacks of an R32UI and an RG16F texture; a rect outside a texture refused; a screenshot checked (red where painted, blue above).

### Offscreen layers in compute

`ComputeDispatch::Layer(unit, layer, [filter])` binds an offscreen layer's colour texture (`AddOffscreenLayer`) to texture unit `unit` for sampling: a `sampler2D` in the GLSL (`texture` / `texelFetch` / `textureSize`), RGBA8 read as 0..1, the colours as the layer was drawn (premultiplied by the quads' alpha blending), row 0 at the bottom. `filter` (`Nearest` by default, or `Linear`) is a GL sampler object bound to the unit for the dispatch only; the layer's composites keep their own. Typical use: a game draws its sim's sources (flames, heat emitters) as quads into an offscreen layer every frame, and the sim's inject pass samples it. A fixed-size layer at the grid's resolution gives one texel per cell (`texelFetch`); a window-sized one is sampled with UVs.

**Which frame.** A dispatch sees the layer **as the previous frame drew it**: compute runs first in the render thread's frame, before anything draws, so a dispatch recorded in update N reads what the game pushed into the layer in update N - 1. Chosen over a second compute stage after the layers are drawn because:
- every compute command keeps one place and one order in the frame (creations, uploads, dispatches and readbacks stay in the order recorded; a late stage would split them);
- the sim's results still reach this frame's drawing: sources one frame old, then sim to screen in the same frame. A late stage would make the sources fresh but the sim's results reach the sprites only the next frame (they draw before it), so a sim drawn by quad materials gains nothing; the latency from a source drawn to its effect on screen is one frame either way;
- the layer is whole when it's read (its quads, GPU particles, lines and wires all drawn).

A layer nothing drew into in the previous frame reads 0 everywhere: offscreen layers are cleared before the composites when unused (above), at creation, and when a window resize reallocates them. A frame `Process` doesn't draw (minimized, no camera) still runs compute, and the layer then holds the last frame drawn.

**Barrier.** None is needed for the layer: it was written by rasterization into a framebuffer, and GL orders framebuffer writes before later texture fetches (`glMemoryBarrier` is for incoherent shader writes: images, SSBOs). The other direction is the compute pass's own end barrier, as for every dispatch.

A layer that isn't offscreen (a visible one, or the window, 0) can't be bound: visible layers aren't cleared when unused, so last frame's content isn't certain. The dispatch is skipped, with one error logged. Engine side: `ComputeRuntime::LayerTextureGL` (the layer's `RenderTexture::GetTextureId`), [src/Render/Compute.cpp](../src/Render/Compute.cpp). Public headers stay GL-free (`LayerID` is a plain `unsigned char`).

Test: `Tests/src/LayerComputeTest.h` (windowed, closes by itself): a 64 x 48 fixed-size offscreen layer, a red rectangle pushed into it from step 10 to 29, a dispatch each step copying the layer (`layer_sample.comp`) and its `textureSize`, read back and checked: tags 11 to 30 hold the rectangle, every other tag an empty layer; a dispatch binding the window is skipped.

### Sim textures in rendering

A compute storage texture can be drawn without a CPU round trip:
- **Materials.** `Material::SetTexture(texture, "uniform")` binds it to the material's shader sampler of that name: a single `sampler2D` (`isampler2D` / `usampler2D` for `R32I` / `R32UI`) of the shader's own, not the renderer's `uTextures`. `Material` lists those samplers when it is made; `SetTexture` returns false (and logs) for a name the shader doesn't have (or the compiler dropped as unused). Units are reserved from 16 up: the quad batch uses 0-15 (`MAX_TEXTURE_INDEX`) and a layer composite 0 and the offscreen sampler slots, so a material's sim textures never meet them. Each material gets units 16, 17... in the order its samplers were first set, up to 8 and `GL_MAX_TEXTURE_IMAGE_UNITS` (read once, when the first material is made; at least 16 on GL 4.3, 32 on most GPUs): past either, `SetTexture` returns false. `Material::Bind` (render thread) binds them and sets the sampler uniforms, then leaves unit 0 active. Set it again to swap the texture (ping-pong); an invalid handle unbinds it; a destroyed texture samples as zero. Any thread: the bindings are a fixed array (atomics), so the render thread reads them while the game writes. Sampling follows the texture's `ComputeFilter`; uv (0, 0) is texel (0, 0), the bottom-left. Works for quad materials and layer / post materials alike.
- **GPU particles.** `Renderer2D::SetGpuParticleWindTexture` (see [GPU particle pools](#gpu-particle-pools)).
- **Barrier.** The compute pass runs first in the frame and ends with `glMemoryBarrier(GL_ALL_BARRIER_BITS)` when it dispatched, so every draw of the frame (texture fetches in quad, layer and particle shaders) sees what the frame's dispatches wrote. Nothing more is needed on the drawing side.
- **Debug view.** `Compute::DebugView(texture, label)` (dev builds, `SC_IMGUI`; nothing in Distrib) draws an ImGui view of a storage texture into the current window, from `System::OnImGui` (the render thread). An engine compute program ([src/Render/ComputeDebug.cpp](../src/Render/ComputeDebug.cpp), compiled the first time, one variant per float / int / uint sampler) paints it into an RGBA8 picture each call: a channel (R, G, B, A, |RG|) through a gray, heat or signed (blue / white / red around 0) map, or RG / RGB as colour, remapped from a [min, max] range, at a zoom (0 = fit the width), bottom row at the bottom. Hovering shows the texel and, when the texture has a readback (`Compute::ReadTexture`), its value and tag; "Auto" fits the range to that readback. The program leaves GL as it found it (program, unit 0, active unit) and puts a barrier for ImGui's sampling. Settings and pictures are kept per texture and label; freed with the compute objects at shutdown.

Sample and test: `Tests/src/SimTextureTest.h` (windowed, closes by itself): a 64 x 48 heat grid diffusing on the GPU (`sim_diffuse.comp`, ping-pong), an upload at the start and a region upload at step 20, every step read back and checked against the same diffusion on the CPU, a quad material sampling the heat (`sim_view.frag`) compared cell by cell on a screenshot, a GPU pool riding a wind texture a compute shader fills (`sim_wind.comp`), and both textures in a `Compute::DebugView` window.

## Text

`Writer` (accessible through `Ui::GetWriter()`) bakes glyphs lazily into atlas pages built from a configurable max size (default 4096). Inline icons: `writer->AddIcon(id, sprite, offset)` then write `\|id\|` in any string passed to `Write()`.

`Sentence` returned by `Write` is a root entity + per-glyph child entities — destroying the root destroys the whole sentence.

## Camera (briefly — see [Camera.h](../include/SandCastle/Render/Camera.h))

- `Camera::main` is the active camera the renderer samples from.
- Default is orthographic; toggle with `SetOrthographic(false)`.
- `Camera::Constraints` for pixel-perfect rendering — call `SetDefault()` for a 16:9 360p baseline.
- With `pxStep` constraints active, the renderer snaps quads to the pixel grid of their layer's framebuffer in `DrawQuad`, translation-only. Without this, centered origins on odd-sized sprites put corners on half pixels at odd scales (1x at 360p, 3x at 1080p) and nearest sampling drops/doubles texel rows. Only quads that can be texel-aligned are snapped — unrotated, whole-pixel size; rotated or fractionally scaled quads (spinning particles, text glyphs) would just wobble. `SetPxZoom` also snaps so the screen-pixels-per-texel scale stays whole (`SnapPxZoom(x)` gives the pxZoom it would land on, without setting it).
- Easing between zoom steps: each frame `SetPxZoomUnsnapped(lerp(from, to, t))` with `from` / `to` from `SnapPxZoom`, then `SetPxZoom(to)` at the end. Resizes keep an unsnapped zoom until the next `SetPxZoom`; art layers follow it ([Art layers zoomed out](#art-layers-zoomed-out)). `GetPxZoom` is the pxZoom in use.
- The near/far planes and the zoom set the [smallest safe z gap](#smallest-safe-z-gap) between overlapping quads.
- `WorldToScreen` / `ScreenToWorld` for hit testing.

## Stats

`Renderer2D::GetStats()` → `{ drawCalls, quadCount }` from the previous frame. Wire it to a debug overlay.

The render thread's CPU frame, split: `Profiling::GetFrameClocks()` ([PATTERNS.md#frame-clocks](PATTERNS.md#frame-clocks)) gives its own work (`renderWorkMs`), the readback poll (`readbackPollMs`, `ComputeRuntime::PollReadbacks`) and the buffer swap (`swapMs`, `SDL_GL_SwapWindow`: vsync and a GPU running behind block there), and the main thread's wait for it (`renderWaitMs`). Safe from any thread.

`Renderer2D::GetGpuProfile()` → where the GPU spends a frame ([GpuProfiler.h](../include/SandCastle/Render/GpuProfiler.h)). The render thread puts a GL timestamp at the end of each phase of its frame: `compute` (the [compute pass](#compute), on frames that ran one), `clear` (the window, the post target, and the sampled layers nothing drew; any other layer is cleared in the section of its first draw), `wait batching`, `sprites` (all quad batches, including a batch drawn early because it filled up), `particles <layer>` (each GPU pool), `composite <layer>` (each layer composite), `post <shader>` (each post pass), `wait imgui`, `imgui`, `cursor`. A section is the GPU time between two stamps; same-label stamps in one frame are summed. Spans (`BeginSpan`/`EndSpan`, a timestamp before and after) measure a stretch inside a section instead: the labelled compute dispatches (`compute <label>`, [Compute](#compute)). A span is listed right after the section it's in, with `Section::within` set: leave those out of a sum of sections. Results are read back a few frames late without waiting (a frame not in yet is dropped) and averaged every half second, with `frameMs` (first stamp to last) and `intervalMs` (frame start to frame start). Render thread only: read it from `System::OnImGui`. Distrib builds don't stamp, so the profile stays empty there. Timestamps follow the GPU timeline, so a section also holds any time the GPU spent waiting for the render thread: the two `wait` sections isolate its long CPU stretches (building the sprite batches, building the dev UI) and read about 0 when the GPU is the bottleneck, so `(frameMs - wait) / intervalMs` is how busy the GPU is.

## Screenshots

`Renderer2D::SaveScreenshot(path)` (any thread) saves the next frame as a PNG at `path`, its folders made as needed. The render thread reads the window's back buffer right after the scene (layers, post passes, UI) and BEFORE the dev ImGui overlay and the software cursor, so neither is ever in the shot; the rect read is `Window::GetSceneRect` (the letterbox when one is set, else the whole even-floored window). One `glReadPixels` per frame that has requests (a few ms at 1080p); the PNG (opaque RGB, top row first) is encoded and written on a detached thread, so the frame never waits for it. `Renderer2D::PendingScreenshots()` counts the files not written yet; a file still being written when the process exits is lost.

## Custom shaders

Drop a `.vert` / `.frag` (and optional `.geom`) into the asset folder. Assets compiles them at startup. Reference by name through `Assets::Get<Shader>("name.shader")`.

For a quad-shader, your vertex layout is fixed (see `QuadData` in [Renderer2D.h](../include/SandCastle/Render/Renderer2D.h)):

```
location 0 vec3 vertexPos
location 1 vec2 uv
location 2 vec4 color
location 3 float texIndex
location 4 vec2 uvMin
```

`uvMin` is the top-left corner of the quad's atlas UV rect, constant over the four corners (locations 0-3 predate it, so declaring it is optional — a shader that omits it is unaffected). `uv` interpolates that origin away, so it is the only way to get **frame-local** coordinates: `vec2 px = floor((vUv - vUvMin) * vec2(textureSize(uTextures[idx], 0)))` is the texel offset inside the current frame — the same sprite pixel every animation frame. Use it for procedural detail that must stay welded to the body instead of crawling when the animation advances. Meaningless for untextured quads (`QuadRenderData::type == 0`, where `uvs` carries a colour): the renderer writes zero there.

Sampler array is bound automatically (`uniform sampler2D u_textures[16]`) — the renderer assigns texture units; sample with `texture(u_textures[int(v_texIndex)], v_uv)`.

For a layer compositing material, the input is the layer's offscreen texture; bind it with `Shader::BindUniformBlock("Scene", ...)` to access the shared scene UBO.

A post-process pass (`AddPostProcessMaterial`) with a float `uIntensity` uniform must leave the image unchanged at `uIntensity` 0: Renderer2D skips it there (see [Post-processing](#post-processing)).
