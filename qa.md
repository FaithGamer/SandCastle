# SandCastle: to try

Newest first. Only the planner writes this file.

## #75 Vendor libs without /GL
- #75: in SandCastle.sln, Rebuild Solution in Release|x64: imgui, box2d, glad and SDL3 rebuild before SandCastle; then
  link girlfriend Release|x64: no C1047/LNK1257. Same in Debug|x64 (and Distrib|x64 if you ship from it).

## #73 Instanced GPU particles
- #73: in Tests main.cpp `#include "WeakGpuBench.h"` and call `WeakGpuBench();`, Release: ~1.5 min, closes by itself;
  the "WeakGpuBench: results" table shows "span inst (#73)" at or below "span gs (#72)" at every count; the fading
  white squares look the same in all three modes; no GL or shader compile errors in the log.
- #73: madman and girlfriend scenes with GPU particles (fire, embers, wind) look exactly as before (sizes, rotation,
  colours, jitter, sprite, blending, overlaps). WindTest and SimTextureTest particles still ride the wind.

## #72 Weak-GPU costs
- #72: in Tests main.cpp `#include "WeakGpuBench.h"` and call `WeakGpuBench();`, Release: runs ~1 min, closes by
  itself; logfile.txt ends with a "WeakGpuBench: results" table: "texture: gpu wait" has lower render work than "cpu
  wait"; "particles ... full" costs about the same at 1k/16k/64k, "span" grows with the count and is much cheaper at 1k
  and 16k; "mixed" in between. No errors.
- #72: madman and girlfriend scenes with GPU particles (fire, embers) look exactly as before, overlaps included.
- #72: Tests' WindTest, SimTextureTest and TextureComputeTest still pass.

## #71 Profiling hooks
- #71: in Tests main.cpp include `ProfilingHooksTest.h` and call `ProfilingHooksTest();` and `JobsTest();` before
  Engine::Launch (Debug): logfile.txt shows every PASS.
- #71: in a game (Debug), from an OnImGui call `Jobs::ShowImGui()`: "Record run times" lists jobs with ms and the pool's
  busy %; "Record waits": each wait row shows main / render / pool.
- #71: `Systems::SetProfilingEnabled(true)`, then `Systems::GetStateProfiles()` lists BurnSys, AirSys... with
  update/fixed/late ms, summing to about the "States" row of `GetProfiles()`.

## #70 GL error check, driver limits
- #70: in Tests main.cpp `#include "GlErrorCheckTest.h"` and call `GlErrorCheckTest();`, Release: closes by itself;
  logfile.txt ends "GL error check test: N passed, 0 failed" and has one line "GL error GL_INVALID_OPERATION (0x502)
  after compute dispatch 'forced bad' (shader compute_test.comp)".
- #70: near the top of any game's logfile.txt, "GL limits:" then one line per limit (after Version/Renderer/Vendor).

## #69 Vsync
- #69: in a game, call `Window::SetVsync(true)`: the frame rate caps at the monitor's refresh; `SetVsync(false)`
  uncaps it.

## #68 Click-through HUD canvas
- #68: in girlfriend, call `SetClickThrough(true)` on the timer bar and van fill bar canvases; start a grab on the play
  area, release it over a bar: the release reaches the game. Press over a bar: the grab starts. The bars draw as before.

## #67 Sprite export KeepData
- #67: open the sprite exporter, export with "Keep data" off then on: the .texture's ImportSettings.KeepData follows
  the box.
- #67: add SC_SPRITE_EXPORT_KEEPDATA to a game's preprocessor defines and rebuild: the box starts checked.

## #66 Textual keys at run time
- #66: in girlfriend's dev "tech" tab, add a new tech cell while the game runs: its localized name and description
  show at once, no restart (once girlfriend calls `Assets::SetTextual` after writing en_tech.textual).
- #66: with any game running, edit a string in a `.textual` file and add a new key, press F5: the changed key shows
  its new text the next time it's read, and the new key is found.

## #65 Error count off
- #65: in girlfriend (once it sets `showErrorCount = false`), Debug: log an error (e.g. a missing sprite name): no red
  count in the top-right corner; logfile.txt still has the error.
- #65: in madman, Debug, same error: the red count still shows (default on).

## #64 Missing frame template
- #64: in girlfriend, comment out the Ui::MakeFrameTemplate call for the run timer bar's texture and start a run: no
  crash, the bar draws without that frame, and logfile.txt says `no frame template for texture "<name>"`. Put it back:
  the bar looks as before.
- #64: buttons and canvases in madman/girlfriend look unchanged.

## #63 Post pass off
- #63: in Tests main.cpp `#include "PostOffTest.h"` and call `PostOffTest();`, Debug. At start the "GPU sections"
  window lists no `post ...` section and says "post target: unused". G turns greyscale on (HUD stays in colour,
  `post post_grey.shader` appears), T a red tint over everything. Both off again: the post sections go within a second.
- #63: girlfriend with the palette mode off: no `post palette_mode.shader` in the GPU profiler; at a run's end it shows.

## #61 Body inertia
- #61: run the Tests physics suite (PhysicsTest): the "#61" checks pass (2x2 box inertia 2.67, an angular impulse
  equal to the inertia gives 1 rad/s, an impulse at a point moves and spins it, an angular impulse wakes a sleeper).

## #60 Indirect dispatch
- #60: in Tests main.cpp `#include "IndirectDispatchTest.h"` and call `IndirectDispatchTest();`, Debug: closes by
  itself in ~2 s; logfile.txt ends "--Indirect dispatch test suite: N passed, 0 failed--", with 3 expected errors
  just before "the 3 errors just above are expected", and PASS for the "compute liquid" profile check.

## #59 Additive sprites
- #59: in Tests main.cpp `#include "AdditiveBlendTest.h"` and call `AdditiveBlendTest();`. Three orange halos over
  characters and four squares: each brightens what's behind (black square glows orange, red goes orange-yellow,
  overlaps toward white), nothing darkened. B switches to Alpha (flat discs covering). L moves the halos between layers:
  same look. Z puts them behind the squares: hidden by the squares, still lighting the characters around.

## #45 Layers below a compositor
- #45: in Tests main.cpp `#include "HeatHazeTest.h"` and call `HeatHazeTest();`. Three soft blobs drift over rows of
  striped characters; inside each, the characters behind wave (strongest at the centre), no grey disc, hole or seam,
  nothing outside changes. H toggles the haze, S cycles strength (4, 10, 24 px), Up/Down zoom (1, 1/3, 0.215): the bent
  image stays lined up; also after a resize and fullscreen. The ImGui GPU profiler shows `below haze` before
  `composite haze` while the haze is on.

## #58 Compute into Textures
- #58: in Tests main.cpp `#include "TextureComputeTest.h"` and call `TextureComputeTest();`, Debug: a square in the
  middle, blue with a red band near its bottom painted by compute into the sprite's own texture; it closes after ~2 s,
  logfile.txt ends "--Texture compute test suite: 12 passed, 0 failed--" (one expected error: a rect outside the texture).
- #58: build girlfriend once against SandCastle main: it still compiles (Texture gained a friend; WaitIfPending moved
  out of line).

## #56 Compute labels
- #56: in Tests main.cpp `#include "ComputeTest.h"` and call `ComputeTest();`, Debug with ImGui on (don't press F1):
  the log ends "--Compute test suite: N passed, 0 failed--", with the four #56 checks ("compute grid" and "compute grid
  b" listed, marked within, after "compute", times inside it). Put main.cpp back after.

## #50 Ui under ImGui
- #50: Debug build of a game with a UiBtn: click inside an ImGui window over the button: it doesn't press. Move the
  window and click the button: it presses. Press on the button, drag onto the window, release: it clicks as before.
- #50: Tests (Debug): ImGuiCaptureTest passes all checks, with two new ones for the Ui switch (logfile.txt).

## #48 Body contacts
- #48: in Tests main.cpp comment out `Benchmark2();` and uncomment `PhysicsTest();`, build and run: the new GetContacts
  checks (contact on the ground, its entity, normal, points, body-frame points on a turned box, reused vector, no
  contacts once apart) all PASS and the suite ends with 0 failed. Put main.cpp back after.

## #47 UpdateRegion
- #47: in Tests main.cpp `#include "UpdateRegionBench.h"` and call `UpdateRegionBench();`. A 1024x1024 page of 16x16
  squares changing colour, each with a dark left and bottom edge. M cycles Stride / Packed / Page; Up/Down sets regions
  per frame (16..1024). Stride and Packed look the same, never sheared; in the per-second log line, 256 regions cost
  far less than one Page upload, and ms/MB stays roughly flat as the count grows. No error in the log.

## #43 Art layers zoomed out
- #43: in Tests main.cpp `#include "ArtUnzoomTest.h"` and call `ArtUnzoomTest();`, Debug, 1920x1080. Top row = art
  layer, bottom row = window layer. Down arrow to pxZoom 2/3: the top row keeps every stripe and checker square. Down
  to 0.215: the top row keeps its whole outline (soft); press P to pan: its outline doesn't flicker (the bottom row's
  does). M switches Smooth / Sharp / Fixed (Fixed = the old dropped pixels). Easing never loses the outline.
- #43: girlfriend at zoom 2/3 and 0.215: character, flames and smoke keep all their pixels, steady while panning.

## #57 Scaffold /MP
- #57: make a project with New SandCastle Project.pyw and build it: VS compiles files in parallel.

## #54 Layer in compute
- #54: in Tests main.cpp `#include "LayerComputeTest.h"` and call `LayerComputeTest();`, Debug: it closes by itself;
  logfile.txt ends "--Layer compute test suite: 6 passed, 0 failed--" (one expected error: the dispatch that binds the
  window on purpose).
- #54: girlfriend after rebuilding the engine: its flame sources layer and compositors look the same as before.

## #53 Sim textures
- #53: in Tests main.cpp `#include "SimTextureTest.h"` and call `SimTextureTest();` (Debug x64). Left: a green heat
  blob spreads, a second spot appears bottom-left at step 20. Right: red particles stream right, blue ones stay a
  dot. ImGui window "Sim textures" shows the heat and wind textures (hover for values, "Auto" fits the range). It
  closes by itself: logfile.txt ends "--Sim texture test suite: N passed, 0 failed--". `SimTextureTest(true)` keeps it
  open.

## #52 Compute core
- #52: in Tests main.cpp `#include "ComputeTest.h"` and call `ComputeTest();`: a window runs ~2 s and closes itself;
  logfile.txt ends "--Compute test suite: 20 passed, 0 failed--". The window goes without a camera for 30 frames on
  purpose (a blank frame or two is expected). This is the first real run of the compute code.
- #52 (optional): in RenderDoc the buffers/textures show as "test input", "test output", "test source", "test out".

## #42 ImGui input capture
- #42: run madman or girlfriend (Debug): click and scroll on the ImGui dev window, type in one of its fields: the game
  underneath doesn't react (no shot, no zoom, no hotkey). Hold fire, move onto the dev window, let go: it stops.
- #42: Tests: `#include "ImGuiCaptureTest.h"` and call `ImGuiCaptureTest();`, Debug, run: logfile.txt "all 13 checks
  passed".

## #46 Wind texture
- #46: in Tests main.cpp `#include "WindTest.h"` and call `WindTest();`, build, run: five rows of particles; only red
  and yellow streak right, green/blue/white stay dots; closes after ~2 s; logfile.txt "Wind test suite: 7 passed, 0
  failed". The first run is the GLSL wind shader's real check (it compiles at runtime).
- #46: madman's fire, blood and beam particles look exactly as before.

## #41 Small engine bugs
- #41: in Tests main.cpp add `#include "SmallFixesTest.h"` and call `SmallFixesTest();`, build Debug, run: a red
  square (left) and a green square (right), the window closes itself after ~2 s, logfile.txt shows "14 passed, 0
  failed" (plus 2 expected "Systems::Get: no system" errors).
- #41: sprite export tool: set "KeepData": true in an exported .texture, re-export the same sprite over it: still
  true.

## #37 Layer crop and AddArtLayer
- #37: in Tests/src/main.cpp add `#include "LayerCropTest.h"` and call `LayerCropTest();`. A 1280x800 window (bars
  top and bottom). Space moves the green picture between the full, fixed (200 rows) and art layers: on each it fills
  the area exactly from bar to bar; on the art layer all 4 corner markers show, sharp. S cycles window sizes
  (1920x1080, 1366x768, 1280x720): the art layer keeps its corners sharp at each.
- #37: madman looks exactly as before.

## #38 SetScope rule
- #38: in a new project made from the scaffold, put `CreateData()` in a system's OnEnterRun: archlint flags it.

## #35 Physics stats
- #35: build Tests and run PhysicsTest: "177 passed, 0 failed" (new checks "stats ...", "SetAwake ...", "point
  velocity ..."). Replaces #29's 160.

## #34 Box2D world destroyed at shutdown
- #34: run madman and girlfriend (Debug) and quit normally: no crash or assert on exit.

## #29 Physics small items
- #29: run PhysicsTest (uncomment it in Tests/src/main.cpp): 160 passed, 0 failed (after the 67b153b fix).
- #29: in PhysicsPlayground or girlfriend, call `Physics::DrawColliders(true)`: every collider shows as colored
  outlines.

## #33 Bench pile sleeps
- #33: Tests, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls, 30.f);`: the log's "t=.. s: awake="
  lines drop to 0 by about t=8-10 s (about 470 bodies left, 530 removed). Then check whether "around box2d" (the sync
  cost, #28) drops once the pile sleeps.

## #26 Physics teleports
- #26: `PhysicsBench();` fill the bucket, rotate it with A/D: the pile turns with the bucket, and small shapes no
  longer pass through the walls.
- #26: `PhysicsPlayground`: the mouse-driven kinematic player shoves dynamic shapes with real speed.

## #25 Box2D on the Jobs pool (and #31's bench rows)
- #25: Tests, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls);`: compare "per sim-second: box2d X ms"
  with 109.0 ms (60 Hz, before #25); note 19 predicts about 45-65 ms with 4 workers. Then `settings.physicsWorkers`
  = 1 (about 109 ms again), 2, 4, 8 in the Tests' EngineSettings (or JSON "physics_workers"); the log line "Physics
  workers: N." shows the count. #31: the log also shows "per sim-second at 60 fps: engine path Z ms", which should
  stay about the same between runs.
- #25: deadlock check: the same run with `settings.jobThreads = 1` (physics workers default to 2), and with
  `jobThreads = 1, physicsWorkers = 8`: it must not freeze.

