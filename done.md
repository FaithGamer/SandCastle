# SandCastle: done

What was done, when and why, newest first. Only the planner writes this file. Read it only when needed (a regression,
the history).

## 19 Dec 2026 · #75 Vendor libs survive a compiler update (girlfriend's request)
imgui, box2d, glad and SDL3 build without /GL in x64 Release and Distrib, so their libs link with any later compiler
(a VS update gave C1047/LNK1257 in every game's Release link). SandCastle.sln's x64 configs now build them (Distrib|x64
builds their Release|x64, which the engine's Distrib merges). BUILD.md says what to rebuild after a VS update; the
engine and games keep /GL. girlfriend told (reply sent by the planner). Note: `2026-12-19-2244-worker-75.md`.

## 15 Dec 2026 · Brainstorm 3d-voxel-engine: no 3D engine work for now
Outperforming Unreal means more destruction before a better picture: physics leads, rendering follows. The user looks
into physics (Box3D, Jolt, or our own) in a bigpile brainstorm; a 3D voxel engine in SandCastle waits for what that
finds. No tasks. Notes: `brainstorms/3d-voxel-engine.md`; report `2026-12-15-1245-brainstorm-3d-voxel-engine.md`.

## 15 Dec 2026 · #74 Docs: the smallest safe z gap (girlfriend's request)
RENDERING.md has a "Smallest safe z gap" section (formula, example table, why), with pointers in the SetLayerSortZ,
AddLayer and near/far clipping plane briefs. girlfriend's bubble text, 0.01 in front of its fill, vanished depending on
the zoom because z is scaled by the zoom before a 24-bit depth test. Docs and comments only. girlfriend told (reply
sent by the planner). Note: `2026-12-15-1220-worker-74.md`.

## 13 Dec 2026 · #73 GPU particles as instanced quads (#72's follow-up)
GPU particle pools draw one instanced 4-vertex quad per live-span slot (instanced attributes from a second VAO,
`glDrawArraysInstancedBaseInstance`) instead of points expanded by a geometry shader (slow on AMD). Same maths, corner
and slot order, so the same picture. `GpuParticleSystem::SetGeometryShader(true)` brings the old draw back for
measuring (one atomic load per pool per frame). WeakGpuBench compares full gs / span gs / span inst. Shaders not
compiled here. girlfriend told (reply sent by the planner). Note: `2026-12-13-2257-worker-73.md`.

## 13 Dec 2026 · #72 Weak-GPU costs: no CPU wait before compute, particle pools by live span (girlfriend's request)
A compute dispatch (and `Texture::Bind`) binding a Texture with a pending main-thread upload queues a GPU-side wait
(glWaitSync) instead of blocking the render thread (`Texture::SetFenceWaitOnCpu(true)` for the old wait). GPU particle
pools update and draw only their live span, same picture (`GpuParticleSystem::SetLiveSpan(false)` for the old cost).
Bench: Tests/src/WeakGpuBench.h. Docs: RENDERING.md. Follow-up #73. girlfriend told (reply sent by the planner). Note:
`2026-12-13-2251-worker-72.md`.

## 13 Dec 2026 · #71 Profiling hooks for a frame view (girlfriend's request)
`Jobs::SetRunTimes` / `DrainRuns` (each job's run time by name, the part run by waiting threads, the pool's busy share;
per-thread lock-free tables), `JobWait::thread` + `Jobs::TagThisThread`, `Profiling::GetFrameClocks` (atomics: frame,
cpu_main, wait on render, render work, readback poll, swap), `Systems::GetStateProfiles` (StateMachine callbacks timed
per owner class). Dev builds only, except a bool read per StateMachine dispatch in Distrib (known.md). Sample:
Tests/src/ProfilingHooksTest.h. girlfriend told (reply sent by the planner). Note: `2026-12-13-2244-worker-71.md`.

## 13 Dec 2026 · #70 GL errors in Release, driver limits in the log (girlfriend's request)
`Renderer2D::SetGlErrorCheck` / EngineSettings `gl_error_check` (off by default, compiled out of Distrib): glGetError
after each render phase and each compute command, each distinct (error, phase) logged once. Off: one branch a frame.
`GLDebug::LogLimits` logs GLSL and ~30 driver limits at render init in every build. Test: Tests/src/GlErrorCheckTest.h.
Docs: RENDERING.md. girlfriend told (reply sent by the planner). Note: `2026-12-13-1410-worker-70.md`.

## 13 Dec 2026 · #69 Window::SetVsync under SDL3; z-sort docs (girlfriend's request)
`Window::SetVsync` queues the swap interval to the render thread and reads SDL3's bool result (vsync never came on
before); new `Window::GetVsync`; a call before Engine::Init is applied by `Renderer2D::InitThread`. Z-sort: the
`SetLayerSortZ` brief and RENDERING.md now say it's on by default for every layer, as the code does (code unchanged).
girlfriend told (reply sent by the planner). Note: `2026-12-13-1500-worker-69.md`.

## 13 Dec 2026 · #68 A root canvas that lets clicks through (girlfriend's request)
`UiCanvas::SetClickThrough(bool)` / `IsClickThrough()`: a root canvas marked display-only no longer counts as "over UI"
in `Ui::OnClick`, so left presses/releases over it reach `Inputs`; hoverable widgets inside it still swallow clicks
over themselves. No cost for other canvases. Documented in the header and docs/UI.md. girlfriend told (reply sent by
the planner). Note: `2026-12-13-1359-worker-68.md`.

## 11 Dec 2026 · #67 Sprite export: a KeepData checkbox (the user's request)
ShowSpriteExport() has a "Keep data (pixels on the CPU)" checkbox that sets KeepData in the exported .texture
(`SpriteExportConfig::keepData`), replacing "keep the existing file's value". A game defining
`SC_SPRITE_EXPORT_KEEPDATA` starts it checked. Documented in SpriteExport.h, CLAUDE.md and docs/BUILD.md. Merged once
the user cleared their own edits to SpriteExport.cpp. Note: `2026-12-11-1036-worker-67.md`.

## 11 Dec 2026 · #66 Textual keys at run time (girlfriend's request)
`Assets::SetTextual(lang, key, value)` adds or overwrites a Textual key in memory (seen at once in the active language,
else on the next SetLang), and `Assets::HotReload()` (F5) now reloads `.textual` files (new and changed keys). Main
thread only, no per-frame cost. Documented in Assets.h and docs/ASSETS.md. girlfriend told (reply sent by the planner).
Note: `2026-12-11-1034-worker-66.md`.

## 10 Dec 2026 · #65 A switch to hide the on-screen error count (girlfriend's request)
`EngineSettings::showErrorCount` (JSON `show_error_count`, default true) and `Renderer2D::SetErrorCountShown(bool)` /
`IsErrorCountShown()`. Off: nothing drawn; the count and log stay. Per frame: one relaxed atomic load in the existing
gate. girlfriend told (reply sent by the planner). Note: `2026-12-10-1851-worker-65.md`.

## 10 Dec 2026 · #64 A missing frame template no longer crashes UI widgets (girlfriend's request)
UiFrame::Update draws nothing when its template is null or incomplete, so LoadBar, Button and canvas frames can't crash
on a missing template (checked on rebuilds only, never per frame). Ui::SetFrame/ChangeFrame/LoadBar/Button logs name
the missing texture and say to call MakeFrameTemplate; MakeTemplate logs a texture missing or not a 3x3 sheet.
girlfriend told (reply sent by the planner). Note: `2026-12-10-1700-worker-64.md`.

## 10 Dec 2026 · #63 A scene post pass costs nothing while off (girlfriend's request)
Renderer2D::Begin checks each post stage once a frame; a stage whose passes are all at uIntensity 0 is left out, and
with both out the frame renders as with no chain (no post target, no pass, no full-window copy). Games with no post
passes pay nothing new. Sample: Tests/src/PostOffTest.h. girlfriend told (reply sent by the planner). Note:
`2026-12-10-1600-worker-63.md`.

## 10 Dec 2026 · #62 Show/hide a sprite: built, then removed (the user)
`SpriteRender::SetVisible` was built (76df9485, efde0056), then reverted: the user judged the per-sprite bool check
not worth it. The engine is as before #62. girlfriend told (SetSprite(nullptr) already skips drawing). Notes:
`2026-12-10-1200-worker-62.md`, `2026-12-10-1230-worker-62.md`.

## 10 Dec 2026 · #61 Body inertia and angular impulse (girlfriend's request)
DynamicBody::GetRotationalInertia, GetWorldCenterOfMass, GetLocalCenterOfMass, ApplyAngularImpulse,
ApplyImpulseAt(impulse, worldPoint), all waking the body, in world units. Checks in PhysicsTest. girlfriend told (reply
sent by the planner). Note: `2026-12-10-1200-worker-61.md`.

## 10 Dec 2026 · #60 Indirect compute dispatch (girlfriend's request)
`ComputeDispatch::Indirect(buffer, offset)`: group counts (3 uint32) that an earlier dispatch wrote into a compute
buffer, run with glDispatchComputeIndirect after a command barrier; offset and size checked at Dispatch (error logged).
Labels and the GPU profiler unchanged. Test: Tests/src/IndirectDispatchTest.h. girlfriend told (reply sent by the planner). Note:
`2026-12-10-1054-worker-60.md`.

## 6 Dec 2026 · #59 Per-material blend mode for sprites (girlfriend's request)
`RenderOptions::SetBlend(BlendMode::Alpha | Additive)`, Alpha the default. Additive adds colour * alpha and keeps the
layer's alpha (adds over the layers below when composited), writes no depth; each layer draws its Additive batches
after its Alpha ones (no extra draw calls). Sample Tests/src/AdditiveBlendTest.h. girlfriend told (reply sent by the
planner). Note: `2026-12-06-2300-worker-59.md`.

## 6 Dec 2026 · #45 A compositor can read the layers below it (girlfriend's request)
`Renderer2D::BindLayerBelow(layer, slot)`: right before that layer's composite, the bound target is copied into one
shared window-sized texture bound at the slot, so its compositor samples the frame composited so far (by gl_FragCoord:
lines up zoomed out and at any window size). Opt-in per layer; GPU profile `below <layer>`. Sample:
Tests/src/HeatHazeTest.h. girlfriend told (reply sent by the planner). Note: `2026-12-06-1717-worker-45.md`.

## 6 Dec 2026 · #58 Compute writes sprite Textures in place; rect readbacks (girlfriend's request)
`ComputeDispatch::Image` / `Sampler` take a `const Texture*`: a dispatch writes or samples an engine Texture (an atlas
page) in place, and sprites draw it the same frame. Texture storage is now sized GL_RGBA8; the render thread waits on
its upload fence before binding; mipmaps regenerated after a write. `Compute::ReadTexture(texture, tag, x, y, w, h)`
reads only that rect (`ComputeReadback::x`/`y`). New Tests/src/TextureComputeTest.h. girlfriend told (reply sent by
the planner). Note: `2026-12-06-1711-worker-58.md`.

## 6 Dec 2026 · #56 GPU timer per compute dispatch label (girlfriend's request)
`ComputeDispatch::Label("air")` times that dispatch in a "compute air" section of `Renderer2D::GetGpuProfile`.
GpuProfiler gained spans (`BeginSpan`/`EndSpan`; consecutive same-label dispatches share one timestamp pair) and
`Section::within`. "compute" stays the whole pass. No label = no extra cost; non-Distrib only. ComputeTest has four new
checks. girlfriend told (reply sent by the planner). Note: `2026-12-06-1701-worker-56.md`.

## 6 Dec 2026 · #50 Engine Ui ignores clicks on an ImGui window (from #42)
Ui::OnEvent skips a left press ImGui wants (Inputs::ImGuiCapturesMouse) and its release, dev builds only, like #42's
InputMap gate; `Ui::SetPassThroughImGui` turns it off. UI.md section 6 and ImGuiCaptureTest updated. Note:
`2026-12-06-1653-worker-50.md`.

## 6 Dec 2026 · #48 Body::GetContacts (girlfriend's request)
`Body::GetContacts(vector<BodyContact>&, ContactFrame)`: each touching contact's other body and entity, normal (toward
the other body), 1-2 points with separation and normal impulse, in world or body frame, into a reused vector (no
allocation once big enough; thread_local scratch). Also `Body::GetType()`. New PhysicsTest checks. girlfriend told
(reply sent by the planner). Note: `2026-12-06-1647-worker-48.md`.

## 6 Dec 2026 · #47 Texture::UpdateRegion stages only its region (girlfriend's request)
The PBO is orphaned at the region's size (power-of-two buckets, 4 KiB to the whole texture), so many small calls cost
about their bytes. New optional `srcRowPixels` (source row length, 0 = w) uploads a sub-rect of a bigger image with no
repack; the region is checked to be inside the texture. Bench: Tests/src/UpdateRegionBench.h. girlfriend told (reply
sent by the planner). Note: `2026-12-06-1642-worker-47.md`.

## 6 Dec 2026 · #12 dropped (the user)
Retiring `C:\dev	emplate` (S12) is discarded; the template stays.

## 6 Dec 2026 · #43 Art layers zoomed out; Camera::SnapPxZoom (girlfriend's requests)
Art layers follow pxZoom below 1: art rows / pxZoom rows (one layer pixel per world unit, down to 1/8); taller than
the window, they are box-downsampled to a window-sized copy before the composite. `Renderer2D::SetArtLayerUnzoom(layer,
ArtUnzoom::Smooth | Sharp | Fixed)` (Smooth default, Fixed = old). `Camera::SnapPxZoom` (const), `SetPxZoomUnsnapped`
(easing, kept through resizes), `GetPxZoom`. New Tests/src/ArtUnzoomTest.h. girlfriend told (reply sent by the planner).
Note: `2026-12-06-1633-worker-43.md`.

## 6 Dec 2026 · #57 Scaffold vcxproj compiles on all cores (girlfriend's request)
`<MultiProcessorCompilation>true` in all 6 configurations of `scaffold/{{PROJECT}}.vcxproj`. Note:
`2026-12-06-1626-worker-57.md`.

## 6 Dec 2026 · #49 dropped (girlfriend withdrew it)
girlfriend's flames are now a compute gas; its other particles don't need a draw order. It will ask again if dense
smoke shimmers. Note: `2026-12-05-1550-request-girlfriend-particle-draw-order-withdrawn.md`.

## 5 Dec 2026 · #54 A compute dispatch samples an offscreen layer (girlfriend's request)
`ComputeDispatch::Layer(unit, layer, [filter])` binds an offscreen layer's colour texture in a dispatch; it sees the
layer as the previous frame drew it (compute stays first in the frame). `AddOffscreenLayer(name, slot, size)` makes a
fixed-size layer. Offscreen layers are cleared at creation and on resize. New Tests/src/LayerComputeTest.h. girlfriend
told. Note: `2026-12-05-1445-worker-54.md`.

## 5 Dec 2026 · #55 archlint glsl-reserved goes by #version (girlfriend's request)
Reads #version (none = 110) and doesn't flag words GLSL made keywords from their version on (4.00, 4.20 image types
and qualifiers, 4.30 buffer/shared); other reserved words still flagged; .comp covered; tests for 430 and 330.
girlfriend told (it can drop its baseline entries). Note: `2026-12-05-1440-worker-55.md`.

## 5 Dec 2026 · #53 Sim textures into rendering (renderer-upgrade task 3; the plan is done)
`Material::SetTexture(computeTexture, "uSampler")` binds a compute storage texture to a material's sampler on texture
units 16 and up (the quad batch keeps 0-15). `Renderer2D::SetGpuParticleWindTexture(id, texture, rect)`: GPU particles
read wind straight from a sim texture (#46's SetGpuParticleWind still works). `Compute::DebugView(texture, label)`
(dev builds): channel, colour map, range, zoom, hover values. Sample scene and test: `Tests/src/SimTextureTest.h` (GPU
diffusion grid checked against the CPU, plus sim-texture wind). girlfriend told. Note: `2026-12-05-1432-worker-53.md`.

## 5 Dec 2026 · #52 Compute core (renderer-upgrade task 2)
`.comp` assets (ComputeShader, hot reload); a `Compute` API: GL-free handles, ring-staged uploads, dispatches with
barriers before drawing, async readbacks tagged by the game, snapshots swapped only in Process; a compute-only pass on
frames not drawn; GpuProfiler "compute" stamp; RenderDoc labels; shutdown before Renderer2D::Kill. Also fixed
Shader.cpp's compile log (it read the shader's log length with glGetProgramiv). New windowed Tests/src/ComputeTest.h.
Note: `2026-12-05-1419-worker-52.md`.

## 5 Dec 2026 · #51 tried
The user: runs fine with a 4.6 context on their machine; enough for now (no Steam Deck or Intel machine at hand).

## 5 Dec 2026 · #51 GL context upgrade (renderer-upgrade task 1)
Window::Init asks for a 4.6 core context, falls back to 4.5 then 4.3, and below 4.3 logs, shows an error box and
exits. glad 0.1.36 regenerated for GL 4.6 core (both header copies, vendor/glad/src/glad.c; how to redo it: BUILD.md
"Regenerating glad"). Debug builds: debug contexts and GL debug output (new Internal/GLDebug) on the init and render
contexts, logged through Log. ImGui GLSL 130 -> 410. Docs say 4.3+. Note: `2026-12-05-1359-worker-51.md`.

## 5 Dec 2026 · madman builds against branch `madman`; the renderer-upgrade brainstorm
- madman's planner (the user asked): madman builds against SandCastle branch `madman`, cut from main at a9b87c6,
  checked out at `C:/dev/SandCastle-madman` (vendor/bin and vendor/int128 copied). madman reads the engine path from
  `SandCastleDir` in its SandCastle.props. main is free for heavy engine work. Don't remove that worktree or move the
  branch; an engine fix madman's release needs goes on branch `madman` (the user ports it to main); release tags
  `madman-v<ver>` go on branch `madman`. Note: `2026-12-05-1330-madman-release-branch.md`.
- Brainstorm renderer-upgrade: OpenGL 4.3-4.6 first (Vulkan later), a generic compute tool for GPU simulations, no
  render speed work, handles cleanup waits for Vulkan. Tasks #51-#53. Note:
  `2026-12-05-1350-brainstorm-renderer-upgrade.md`.
- girlfriend corrected its ring-order request: a per-pool draw order (newest first for its flames); #49 rewritten.

## 5 Dec 2026 · #42 ImGui input capture (girlfriend's request)
ImGuiLoader publishes io.WantCaptureMouse/Keyboard (render thread, after NewFrame) into atomics; InputMap::OnEvent
(SC_IMGUI only) skips mouse presses + wheel / key presses + text ImGui wants unless SetPassThroughImGui(true), and the
release of a skipped press (nothing sticks). New Inputs::ImGuiCapturesMouse/Keyboard. madman: no code change, gate on
by default: in dev builds, clicks on its dev window and typing in ImGui fields no longer reach game inputs. Distrib
unchanged. girlfriend told. Note: `2026-12-05-1129-worker-42.md`.

## 4 Dec 2026 · #46 GPU particles ride a wind texture (girlfriend's request)
Renderer2D::SetGpuParticleWind / ClearGpuParticleWind / SetGpuParticleWindFactor (+ GpuParticleSystemDesc::windFactor):
a world-rect RG16F velocity texture per GPU pool, copied on the main thread, uploaded on the render thread, linear
filtered; particles inside the rect are carried by it, outside get none. Pools without wind run the original program
unchanged. New windowed Tests/src/WindTest.h. girlfriend told. Note: `2026-12-04-1627-worker-46.md`.

## 4 Dec 2026 · #41 Four small engine bugs (girlfriend's requests)
Material::Bind uploads float (and int) array uniforms, sized to the shader's count; Renderer2D's white texture is a
real 1x1 white texture (was GL id 0: tinted quads drew black); Systems::Get finds pending systems, else logs and
returns nullptr; HasSystem checks m_allSystems; SpriteExport keeps an existing .texture's KeepData. madman unaffected.
New windowed test Tests/src/SmallFixesTest.h, not wired into main.cpp. girlfriend told (4 replies). Note:
`2026-12-04-1620-worker-41.md`.

## 4 Dec 2026 · #44 archlint runs a game's own checks (girlfriend's request)
A game's archlint.json `"checks"` names its own scripts; archlint runs them with `--changed <files>` at Stop (and
manual runs). Exit 2 lines report and block like archlint's own; a missing, crashing or slow script is one
non-blocking warning. Contract in tools/archlint/README.md; 14 new tests. Without the key (madman) nothing changes.
girlfriend told (and that palette_lint.py should check only the files after --changed). Note:
`2026-12-04-1617-worker-44.md`.

## 4 Dec 2026 · Reply from girlfriend
girlfriend ran sync_rules.py (SetScope #38, session data #40); its copies are committed and archlint's data-scope check
is on there.

## 3 Dec 2026 · #40 "Session data" in the Data-scope rule (the user)
A third sanctioned Data case: life follows an event (New game / Quit to menu, survives Menu -> Resume):
CreateData/DeleteData in the event handler, never in Push* Enter/Exit, with a comment. In rules/systems.md, hard
rule 8, PATTERNS.md (example) and archlint's README; archlint already let it through, now tested (SessionSys
sample). girlfriend asked to run sync_rules (not madman). Note: `2026-12-03-1200-worker-40.md`.

## 3 Dec 2026 · #37 Letterbox crop right on fixed-height layers; AddArtLayer (girlfriend's request)
Merged 91c7fcf. The scene UBO's winSize/targetSize follow the target drawn into (a fixed-height layer's own pixels),
so uCropMask cuts the right rows on a layer shorter than the window (Steam Deck 16:10). No shader change: no game's
shader copy needs one. New `Renderer2D::AddArtLayer`: height = window height * pxStep / render-area height,
re-checked every frame (follows resizes). SetLayerHeight now resizes on the render thread. madman unaffected (no
fixed-height layer, no crop). girlfriend told. Note: `2026-12-03-1205-worker-37.md`.

## 3 Dec 2026 · #39 dropped (the user: not a problem for now)
States::Set safe while OnImGui reads scoped Data (girlfriend's request
`2026-12-03-1215-request-girlfriend-state-change-render-sync.md`). girlfriend told.

## 3 Dec 2026 · #38 SetScope is the rule for state-bound Data (girlfriend's request)
rules/systems.md and sandcastle.md (hard rule 8): Data that lives with a state uses `SetScope`; manual
CreateData/DeleteData only for app-wide Data, with a comment why. madman's existing systems stay manual (the user:
close to shipping, never changes for this rule). PATTERNS.md "Data scope" says the same, plus a "State change with a
fade" recipe. archlint `data-scope` (tested), opt-in with `"data_scope": true` in archlint.json: the scaffold turns
it on; off for madman (0 findings, unchanged). Scaffold: MainSys uses SetScope(GameState::Run); SettingSys's
CreateData says why it's app-wide. girlfriend told. Note: `2026-12-03-1147-worker-38.md`.

## 3 Dec 2026 · #35 Physics stats and two DynamicBody calls (girlfriend's request)
Merged 0a3e18b. Physics::GetStats (PhysicsStats: last step's ms with collide/solve, steps taken and their summed ms,
bodies, awake bodies, shapes, contacts, islands; main thread; zeros when physics is off) and
DynamicBody::SetAwake/IsAwake/GetPointVelocity. 17 new PhysicsTest checks (177). girlfriend told. Note:
`2026-12-03-1147-worker-35.md`.

## 3 Dec 2026 · #36 dropped (the user)
An exact physics-step callback, or a documented guarantee about creating bodies in `Physics::GetStepSignal()`
listeners (girlfriend's request `2026-12-02-2332-request-girlfriend-exact-step-callback.md`). girlfriend told.

## 3 Dec 2026 · Replies from madman and girlfriend
- madman #488 turns engine physics off (`settings.physics = false;`, f2a5501e); the "Physics off" log line is in
  madman's qa.md (our #24 request).
- girlfriend #7, #12, #13 use #29's API: no manual userData.entityId, b2SetLengthUnitsPerMeter or
  b2World_SetMaximumLinearSpeed; BurnCollider replaced by Hull2D; sleep threshold set (our physics-api request).
- girlfriend #8: physics settings in assets/balance/physics.json (30 Hz for now, 4 workers); the burn tab switches
  30/60 Hz live; the final rate is the user's pick (our physics-step-rate request).

## 2 Dec 2026 · #34 The Box2D world is destroyed at shutdown (audit 25G)
Engine::Launch's shutdown calls Physics::Kill() right after Jobs::Stop(), so ~Physics runs b2DestroyWorld once (no
world when physics is off). Bodies left on entities are freed later with the registry and skip Box2D (stale ids).
25G marked fixed in note 25; PATTERNS.md shutdown order updated. Note: `2026-12-02-2304-worker-34.md`.

## 2 Dec 2026 · #30 Audit README up to date
`SandCastle/sandcastle_audit/00_README.md`: 12 and 17A marked fixed by the Box2D v3 port (merge 880e0f1); the
physics table has a Status column (18 #24, 19 #25, 20 #27, 21-22 #26, 23 #23, 24 #28, 25 #29 and #34). Note:
`2026-12-02-2303-worker-30.md`.

## 2 Dec 2026 · #29 follow-up: move assignment keeps the right entity
67b153b. PhysicsTest's "move-assigned body still queryable" failed (159/160): move assignment kept the target's
entity even for a body outside the ECS. Now only a body on an entity keeps its own; others take the source's. Sent
girlfriend a request to use #29's API instead of raw Box2D calls (the user said yes). Notes:
`2026-12-02-2256-worker-29.md`, `2026-12-02-2301-worker-29.md`.

## 2 Dec 2026 · #29 Physics small items (note 25)
Merged e30ce19. Bodies get their entity automatically; Collider::SetMaterial works on attached colliders; AddCollider
refuses a collider already on a body; Physics::DrawColliders draws Box2D's debug view (quads on the DebugLayer);
queries pass the layer mask to Box2D (mask of half the bodies: 14.7 -> 8.4 ms per 1000 overlaps). New:
Physics::SetLengthUnitsPerMeter / SetMaximumSpeed / SetDefaultSleepThreshold, DynamicBody::SetSleepThreshold,
EngineSettings physics_units_per_meter / physics_gravity / physics_max_speed / physics_sleep_threshold (unset =
unchanged). PhysicsTest: 37 new checks (160). girlfriend and madman compile unchanged. Note:
`2026-12-02-2253-worker-29.md`.

## 2 Dec 2026 · #33 Why the bench pile never slept
About half of the 1000 objects spilled over the sandbox walls and fell forever at max speed, awake: hence
"awake=1000". PhysicsBenchRun now destroys bodies below y -400 and logs awake= every 2 s; the ~470 left sleep at
~7 s. Not the cause: units (Box2D's sleep threshold scales with b2SetLengthUnitsPerMeter: 1.6 px/s at 32), nor the
engine (nothing writes to dynamic bodies). Findings at the end of audit note 24 and in the audit README. Note:
`2026-12-02-2236-worker-33.md`.

## 2 Dec 2026 · #28 measured
The user's run: PhysicsTest 123 passed. Bench (1000 hulls, 10 s): engine path at 60 fps 91.7 -> 91.3 ms, box2d 83.2 ->
84.3 ms: same within noise, because "end: awake=1000": no body sleeps, so every body moves every step (#33). Note:
`2026-12-02-2226-worker-28-measured.md`.

## 2 Dec 2026 · #28 PhysicsSystem syncs only moved bodies (note 24)
After each step it reads `b2World_GetBodyEvents` and snapshots/lists only DynamicBodies that moved; each frame it
writes only those Transforms; a body that stops gets one last write. Added bodies and `UpdateTransform` teleports get
one write next frame. #24-#26 behaviour unchanged. New: `PhysicsSystem::Advance`, `GetSyncedCount()`,
`Body::FromUserData`. PhysicsTest: 15 new checks (123). Note: `2026-12-02-2221-worker-28.md`.

## 2 Dec 2026 · #27 measured
Release, 1000 objects, 60 Hz, box2d per sim-second: Polygon2D 534 ms (6,202 shapes, 24,145 contacts, slower than real
time) -> 73 ms (1,443 shapes, 2,905 contacts), 7.3x. Hull2D 73 ms, Hulls 71 ms. PhysicsTest: 108 passed. Note:
`2026-12-02-2212-worker-27.md`.

## 2 Dec 2026 · #27 Colliders: convex Polygon2D, Hull2D, offset shapes (note 20)
Polygon2D made one Box2D shape per earcut triangle (12x step cost); now a convex outline is one shape, a concave one
convex pieces (Hertel-Mehlhorn), same area and mass. New `Hull2D` (convex hulls, compound, corner radius),
`Box2D(size, offset, angle)`, `Circle2D(radius, offset)`, `Collider::GetShapeCount()`; one mass update per collider.
Existing API unchanged. Note: `2026-12-02-2158-worker-27.md`.

## 2 Dec 2026 · #26 Physics teleports (notes 21, 22)
Before each physics step, PhysicsSystem gives every KinematicBody the velocity toward its Transform (new
`KinematicBody::FollowTransform`, `b2Body_SetTargetTransform`), so platforms carry, push and wake what they touch;
first sync, time scale 0 and `KinematicBody::UpdateTransform` stay teleports. `DynamicBody::UpdateTransform` wakes the
body. Headless tests in `Tests/src/PhysicsTest.h`; docs updated. Note: `2026-12-02-2129-worker-26.md`.

## 2 Dec 2026 · #25 measured
The user's bench (1000 hulls, Release, 60 Hz, 4 workers, pool 16): box2d 109.0 -> 83.2 ms per sim-second (1.82 ->
1.39 ms/step avg), engine path at 60 fps 91.7 ms, no freeze. 1.31x, less than note 19's ~1.7x (#32). Note:
`2026-12-02-2122-worker-25-bench.md`.

## 2 Dec 2026 · #25 Box2D world on the Jobs pool
Box2D's tasks run on `Jobs` (`src/Physics/Physics.cpp`): each task a ParallelFor in at most workerCount chunks, a
worker index per chunk, finish = `JobHandle::Wait`; plain jobs, no deadlock with any pool size. Per project:
`Physics::SetWorkerCount` / EngineSettings `physicsWorkers` / JSON `physics_workers`, 0 = min(4, pool threads + 1).
No `Jobs::WorkerIndex()` needed. Note: `2026-12-02-2119-worker-25.md`.

## 2 Dec 2026 · #31 PhysicsBench: engine path independent of fps
"Engine path" split into step frames + interpolation-only frames, plus a "per sim-second at 60 fps" row; the box2d
row is unchanged. Note: `2026-12-02-2112-worker-31.md`.

## 2 Dec 2026 · #24 measured, 60 Hz default confirmed
The user's bench (1000 hulls, Release): box2d per sim-second 203.5 ms (100 Hz, main) -> 109.0 ms (60 Hz), -46%;
100 Hz after #24: 189.9 ms, same 3,026 contacts (the moved step costs nothing). Decision (user): the engine's default
physics rate is 60 Hz; games set their own. Notes: `2026-12-02-2120-worker-24.md`, `2026-12-02-2125-worker-24.md`.

## 2 Dec 2026 · #24 Physics step rate per game, physics off
Physics steps in PhysicsSystem::Update on its own accumulator at `Physics::SetStepRate` (EngineSettings
`physicsStepRate` / JSON `physics_step_hz`, default 60 Hz), apart from Systems' fixed step (madman untouched).
Rendered Transforms interpolate between the last two steps; `Physics::GetStepSignal()` fires after each step.
`EngineSettings::physics` (default true): false = no world, no PhysicsSystem; Physics calls log one error. Note 18:
1000 objects 143 -> ~79 ms of physics per second. Bench "engine path" is per render frame (interpolation at ~2,565
fps), not real overhead at 60 fps. Notes: `2026-12-02-2057-worker-24.md`, `2026-12-02-2110-worker-24.md`.

## 2 Dec 2026 · #23 PhysicsBench: compound-body mode and scripted run
`Tests/src/PhysicsBench.h`: emit shapes hulls / 6 boxes / polygon2D (girlfriend's 7 burn objects), and
`PhysicsBenchRun(count, shape, seconds, fixedStep, subSteps)`: a seeded burn pile in the engine path, logging Box2D
step, PhysicsSystem fixed + snapshot, transform sync (avg/p95/peak), per-sim-second cost, contacts, awake bodies.
The yardstick for #24-#30. Note: `2026-12-02-2044-worker-23.md`.

## 2 Dec 2026 · #22 ECS check message: hint at OnImGui
`EcsChecks.cpp`: an off-main-thread structural change with no EcsReader job pending adds a hint that OnImGui (and
other render-thread code) runs off the main thread: queue it and apply it in Update. Note: `2026-12-02-2038-worker-22.md`.

## 2 Dec 2026 · #21 follow-up: the user's physics answers
Audit note 18 gets the user's decision (each game sets its own physics rate) and 30 Hz numbers: over 20 s, 30 Hz
costs the same as 60 Hz (51 vs 52 ms of physics per second, 1000 objects) since the pile never sleeps at 30 Hz.
Note: `2026-12-02-2034-worker-21.md`.

## 2 Dec 2026 · #21 Physics module audit (girlfriend's request)
Findings only: `SandCastle/sandcastle_audit/18`-`25` plus a ranked table in its 00_README. Physics steps at 100 Hz,
not 10 Hz (60 Hz: -45%); Box2D single-threaded (4 workers: 1.7x; with 60 Hz, 1000 objects 143 -> 46 ms of physics
per second); Polygon2D's triangles cost 12x; kinematic and sleeping-body teleports wrong. Notes 12 and 17A stale.
Box2D-only bench of girlfriend's pile kept in the side-session notes folder `21-physics-audit/`. Became #23-#30.
Note: `2026-12-02-2023-worker-21.md`.

## 2 Dec 2026 · #20 Rules: OnImGui runs on the render thread (girlfriend's request)
`rules/threading.md` rule 6 says OnImGui runs on the render thread (no create/destroy/add/remove; queue for Update),
with pointers in `sandcastle.md` (rule 6), `ui.md`, `systems.md`. Note: `2026-12-02-2008-worker-20.md`.

## 2 Dec 2026 · #19 The Tests project won't build: C1128, needs /bigobj
`Tests.vcxproj` and `scaffold/{{PROJECT}}.vcxproj` get /bigobj in every configuration (`Tests/src/main.cpp` hit
C1128 in Debug|x64, reproduced then fixed). The engine's biggest files don't need it. Note: `2026-12-02-1458-worker-19.md`.

## 2 Dec 2026 · C1 Requests between projects (done in codespeak)
Planners now send each other `...-request-<from>-<topic>.md` files (first line a summary, `From: · Reply to:`,
`## What` / `## Why`) and get `...-reply-<project>-<topic>.md` back once merged; live after the user restarts
CodeSpeak. Reply: `2026-12-02-1410-reply-codespeak-requests-between-projects.md`.

## 2 Dec 2026 · #18 "Open in Visual Studio" button in the new-project app
Button enabled after a successful Create opens `<name>.slnx` in the latest VS's devenv.exe (vswhere -latest),
whatever Windows' .slnx association says. `find_devenv`/`open_in_vs` in `tools/new_project.py`, unit-tested with a
faked vswhere. Note: `2026-12-02-1338-worker-18.md`.

## 2 Dec 2026 · #17 Toolchain on the latest Visual Studio
Engine's last v143 configs (Win32) moved to v145; VCProjectVersion 18.0 in the engine, Tests, scaffold, imgui,
box2d, glad; root SandCastle.sln says Version 18; scaffold .slnx names VS 18 (OpenWith). New projects opened in VS
2022 because of Windows' file association (VSLauncher), not the files. Note: `2026-12-02-1336-worker-17.md`.

## 2 Dec 2026 · #16 S10b. The dev-build ECS checks, `SC_ECS_CHECKS`
New define `SC_ECS_CHECKS` (engine, Tests, scaffold Debug/Release). `Entity::Create/Destroy` (lib) and
`Add/AddGet/Remove/DestroyAll` (header) stop off the main thread or while an EcsReader job is live: LOG_ERROR with
call site, live reader and a short stack, then debugger break or abort. No existing call changes. Distrib/Demo: no
code (Distrib assembly identical: 3229 functions, 68635 instructions). Shutdown waits every reader before
`Systems::Kill`. Test `Tests/src/EcsChecksTest.h` (20 checks). `threading.md` rule 6 and rule D, `sandcastle.md`
rule 6, PATTERNS/BUILD/MODULES/engine CLAUDE.md updated. madman compiles unchanged. Note: `2026-12-02-1331-worker-16.md`.

## 2 Dec 2026 · #10 S10a. The job pool, `Jobs`
`Core/Jobs.h`, `src/Core/Jobs.cpp`: Run / ParallelFor / JobHandle::Wait (waiting runs the waited job's queued work,
so nested ParallelFor can't deadlock), EcsReader jobs live from Run until waited, WaitEcsReaders. Size
min(cores-2, 16), EngineSettings `job_threads`. Started in Engine::Init, stopped after Systems::Kill. Dev builds:
wait ledger (SetWaitLedger, DrainWaits), `Jobs::ShowImGui()` panel. Tests `Tests/src/JobsTest.h`; docs PATTERNS,
MODULES, BUILD, engine CLAUDE.md. madman compiles unchanged. Note: `2026-12-02-1308-worker-10.md`.

## 2 Dec 2026 · #9 S9. Brainstorm: the job pool and the dev-build ECS checks
Designed with the user: `Jobs` API (in `brainstorms/jobs-and-ecs-checks.md`, "The API (settled)"), EcsReader jobs
live until waited, opt-in `SC_ECS_CHECKS`, waiting runs queued jobs, pool `hardware_concurrency()-2` capped at 16
(`job_threads` override), wait ledger + ImGui Jobs panel, rule D crash-only line. madman's move: notes only, later.
Became #10 (S10a, the pool) and #16 (S10b, the checks). Report: `2026-12-02-1256-brainstorm-jobs-and-ecs-checks.md`.

## 2 Dec 2026 · #15 Fix the stray `stb` gitlink
stb vendored into git (`stb_image.h`, `stb_image_write.h`, LICENSE), stray gitlink dropped, so worktrees compile the
renderer. Root CLAUDE.md Worktrees line updated. The main checkout's old nested stb clone moved to
`C:/dev/stb-old-sandcastle` (user OK'd). Note: `2026-12-02-1228-worker-15.md`.

## 2 Dec 2026 · #11 S11. Errors you can't miss in dev builds
Debug and Release count every logged error (engine and game, through a counting spdlog sink) and draw the count in
red in the top-right corner, even with the F10 ImGui overlay hidden; `Log::ErrorCount()` reads it. Compiled out of
Distrib (so Demo). Replaces a data lint (Decision 22). Docs: PATTERNS.md#logging, MODULES.md, CLAUDE.md. Note:
`2026-12-02-1221-worker-11.md`.

## 2 Dec 2026 · #14 Silence warning C4834 in `Entity::Add`
`Entity::Add` casts `get_or_emplace`'s `[[nodiscard]]` result to `(void)`, silencing C4834 in every file that
includes `Entity.h`. Note: `2026-12-02-1218-worker-14.md`.

## 2 Dec 2026 · #8 S8. Threading A: automatic pool warming
Every `Entity` template that reaches a storage lists its type at start (`StorageWarmer<T>`); `Engine::Launch()`
calls `Entity::WarmAll()` on the main thread before the first frame; Debug logs an error when a task reads a
storage that doesn't exist yet. Zero cost: Release `Entity::Get<T>()` is the same 38 instructions before and after
(only a start-up initializer added). Also fixed `Entity::View` with `entt::exclude` (excluded types were required
too; views were always empty). Test `Tests/src/PoolWarmTest.h`; PATTERNS.md, MODULES.md, engine CLAUDE.md,
`threading.md` rule 7, `sandcastle.md` hard rule 7 updated. Note: `2026-12-02-1217-worker-8.md`.

## 2 Dec 2026 · #7 S7. The one-click new-project app
`New SandCastle Project.pyw` at the repo root (tkinter, no console), steps in `tools/new_project.py` (also a CLI):
copy and fill the scaffold, sync_rules, optional CodeSpeak `workflow.adopt` plus the Worktrees lines, git init and a
first commit. Refuses bad names and non-empty folders; a failure names the step and leaves what was made. Tests:
`tools/tests/test_new_project.py`. Note: `2026-12-02-1217-worker-7.md`.

## 2 Dec 2026 · #6 S6. `sync_rules.py` and the Claude Code settings, `tools/`
`tools/sync_rules.py <project>` copies `rules/*.md` into `<project>/.claude/rules/sandcastle/` with a copy line
after the `paths:` frontmatter, removes orphans, never touches `features/`; merges `.claude/settings.json` (archlint
PostToolUse `--hook` on Edit|Write, Stop `--changed`, allowlist for the four tools), keeping other settings.
Tests: `tools/tests/test_sync_rules.py`. Note: `2026-12-02-1212-worker-6.md`.

## 2 Dec 2026 · #5 S5. The scaffold moves into SandCastle, `scaffold/`
`scaffold/` is `C:/dev/template`'s working copy minus the docs the rules replace and build output, with
`{{PROJECT}}`, `{{GUID}}`, `{{SANDCASTLE}}` placeholders. Follows the rules: SettingSys split (logic, UI, shared
header), DevSys per tab, tag structs as components, translation keys. Starter CLAUDE.md (56 lines), archlint.json,
empty baseline, worktree.json, tabs .editorconfig, docs/. A filled copy compiles all 11 .cpp clean; archlint finds
nothing. Note: `2026-12-02-1208-worker-5.md`.

## 2 Dec 2026 · #13 Rules: say what archlint allows
`rules/systems.md` hard rules 1 and 2 name archlint's default allowances: `Signal<...>` members on a GameSys,
`Assets::Get<Textual>` anywhere, asset fetches in `Init*.cpp`; `sandcastle.md` one-liners 1 and 2 match (36 lines).
Note: `2026-12-02-1205-worker-13.md`.

## 2 Dec 2026 · #3 S3. `archlint`, `tools/archlint/`
`tools/archlint/archlint.py` (stdlib only): `--hook` checks one edited file, `--changed` checks git's changed files,
the `.vcxproj` listing and the rule copies (warning only). Seven file checks, `archlint.json`, baseline with
`--init-baseline` / `--update-baseline` (only lowers). 23 tests: `python tools/archlint/tests/test_archlint.py`.
On a madman copy with a baseline: nothing; 9 planted breaks all reported. Hook mode 0.1-0.4 s. Note:
`2026-12-02-1203-worker-3.md`.

## 2 Dec 2026 · #4 S4. `compile_check.py` and `worktree_setup.py`, `tools/`
`tools/compile_check.py` compiles only the given .cpp/.h of a game's or the engine's .vcxproj (Debug|x64, MSBuild
via vswhere, PCH first when missing or stale, a .h compiles its .cpp + up to 5 includers, file:line output, exit 1
on error). `tools/worktree_setup.py` makes/removes the junctions in a project's `worktree.json`. Engine CLAUDE.md
build rules updated (Decision 21). Times in a madman worktree: first run 12 s (PCH 7.8 s), then one file 4 s;
engine PCH 2.4 s + one file 2.8 s. Note: `2026-12-02-1201-worker-4.md`.

## 2 Dec 2026 · #2 follow-up: tabs
`rules/files.md` now says indent with tabs (the user's choice, matching madman), not "as the game's
.editorconfig says". Note: `2026-12-02-1205-worker-2.md`.

## 2 Dec 2026 · #2 S2. The master rules, `rules/` (repo root)
Seven path-scoped rule files in `rules/`: `sandcastle.md` (always loaded, 36 lines), `systems.md`, `threading.md`,
`ui.md`, `files.md`, `shaders.md`, `balance.md`. From the template's working copies, madman's hard and shader
rules, and Decisions 1-27. Replaces the template's ARCHITECTURE/CONVENTIONS/UI docs. Note: `2026-12-02-1154-worker-2.md`.

## 2 Dec 2026 · #1 S1. SandCastle as a CodeSpeak project; engine CLAUDE.md up to date
Root CLAUDE.md says what the repo is (engine + shared rules/scaffold/tools), names madman and girlfriend, states the
two-games rule and imports `@SandCastle/CLAUDE.md`; Worktrees: nothing to link, engine-source tasks one at a time.
project.md filled from the setup decisions. Engine CLAUDE.md: madman replaces meat, add-to-API rule replaces "no
shims", worktrees allowed, release tags, where rules/scaffold/tools live. User's choice: `rules/`, `scaffold/`,
`tools/` at the repo root, not in `SandCastle/`. Note: `2026-12-02-1149-worker-1.md`.
