# SandCastle: known flaws

Known and not being fixed now, newest first. Only the planner writes this file.

- (13 Dec 2026) #73's instanced particle shaders were never compiled by the worker (no GL context): a mistake shows
  as a shader compile error and no GPU particles; the measuring switch costs one atomic load per pool per frame
  (#73's note)
- (13 Dec 2026) GPU particle live span is a bound: with mixed lives, one long-lived particle keeps every slot spawned
  after it in the span; `Texture::Reload`/`Destroy`/`SetWrapping` still wait on the CPU (#72's note)
- (13 Dec 2026) Distrib: the StateMachine template (compiled in the game, which lacks the engine's defines) reads a
  lib bool per Update/Fixed/Late dispatch and keeps a null owner pointer per callback, for #71's per-system state times
  (#71's note)
- (11 Dec 2026) Text built by `Ui::TextLoc` keeps its old string after F5 or `Assets::SetTextual` until the next
  language change; a key removed from a `.textual` file stays in memory until restart (#66's note)
- (10 Dec 2026) The post target stays allocated once used, even with every pass off (memory only); passes still can't be
  added or removed after Engine::Launch: uIntensity 0 is the off switch (#63's note)
- (6 Dec 2026) A layer compositor that divides by alpha, or an offscreen layer read as a mask by its alpha, sees no
  coverage where only additive light was drawn (#59's note)
- (6 Dec 2026) BindLayerBelow's copy is nearest-filtered (sub-pixel haze offsets step by whole pixels); a slot shared
  with an offscreen layer or a bound depth gets the copy for the rest of that frame's composites (#45's note)
- (6 Dec 2026) One readback snapshot per compute texture: a rect and a whole readback of the same texture are "newest
  wins"; a dispatch writing a Texture and an UpdateRegion of the same texels in one frame aren't ordered (#58's note)
- (6 Dec 2026) A UiBtn under an ImGui window still highlights on hover (only clicks are gated, #50's note)
- (6 Dec 2026) Each Texture::UpdateRegion call still makes a fence and a glFlush (a fixed cost per call); with
  useMipmaps on, every call regenerates the whole mip chain (#47's note)
- (6 Dec 2026) While easing below pxZoom 1, an art layer's target is reallocated each frame its row count changes
  (#43's note)
- (6 Dec 2026) Window-sized layers still drop texels below one screen pixel per world unit; art layers stop growing
  below pxZoom 1/8 and drop texels again (#43's note)
- (5 Dec 2026) Pixel snapping (pxStep cameras) on a fixed-size offscreen layer with another aspect than the window's
  uses its height's scale for both axes: quads may be off by under a pixel horizontally (#54's note)
- (5 Dec 2026) Each material can bind up to 8 sim (compute) textures (#53's note)
- (5 Dec 2026) OpenGL 4.3-4.6 (#51) was only tried on the user's machine (4.6 runs fine); the Steam Deck and an
  Intel GPU are untried (no other machine yet)
- (4 Dec 2026) Each GPU particle pool holds its own copy of the wind texture: several pools on one grid upload it
  once each per tick (a few KB each, fine for a coarse grid) (#46's note)
- (3 Dec 2026) archlint `data-scope` only sees handlers defined in the same file as their `Push*` call, and calls
  made directly in the handler (not through a helper) (#38's note)
- (3 Dec 2026) No engine helper for a state change with a fade (a stock FadeSys or `States::FadeTo`): PATTERNS.md
  has the recipe; worth it if a second game wants one (#38's note)
- (2 Dec 2026) Collider debug lines show where the last physics step left a body; a DynamicBody's interpolated
  sprite can trail its outline by up to one step (#29's note)
- (2 Dec 2026) Rounded hull corners (Hull2D radius) are drawn sharp in the collider debug view (#29's note)
- (2 Dec 2026) A dense pile of hundreds of bodies may never sleep under Box2D's defaults: it's one island and a few
  bodies keep creeping at 2-50 px/s under its weight; Box2D sleeps a whole island or nothing (sleep threshold
  10 px/s: asleep at 38.6 s). Box2D's behaviour, not the engine (#33's note; audit note 24, end)
- (2 Dec 2026) A sleeping DynamicBody's Transform is no longer rewritten every frame: moving it by hand (not via
  `UpdateTransform`) stays until the body moves again; documented in Body.h and PATTERNS.md (#28's note)
- (2 Dec 2026) `Body::FromUserData` uses `offsetof` on a polymorphic class (conditionally supported; fine on MSVC)
  (#28's note)
- (2 Dec 2026) Box2D on the Jobs pool gains 1.31x at 4 workers (109.0 -> 83.2 ms per sim-second), less than note 19's
  ~1.7x; suspects: notify_all wakes all pool threads, a wake per task, one allocation per task. Not pursued (the
  user dropped #32)
- (2 Dec 2026) Hull2D's debug wireframe joins its pieces into one line strip (collider wireframes are dormant anyway);
  Box2D welds points closer than 5 mm, so tiny Polygon2D slivers are dropped, as before (#27's note)
- (2 Dec 2026) A kinematic body slower than Box2D's sleep threshold (0.05 units/s) is placed by teleport each step,
  so it carries nothing at that speed (#26's note)
- (2 Dec 2026) Box2D's solver workers spin for the whole solve, holding up to `physicsWorkers` pool threads during
  the step; other jobs queued then wait. Fine at 4, worth knowing at 8+ (#25's note)
- (2 Dec 2026) `Physics::SetWorkerCount` only applies while the world has no bodies; otherwise it warns and keeps the
  count (#25's note)
- (2 Dec 2026) With physics off, a Body is created empty (one error); calls on it that reach Box2D (GetPosition,
  SetVelocity...) aren't guarded and would crash. No game creates bodies with physics off (#24's note)
- (2 Dec 2026) Game FixedUpdate code applying forces runs at Systems' rate, physics at its own: forces add up between
  steps. No game does this today; per-step code goes on `Physics::GetStepSignal()` (#24's note)
- (2 Dec 2026) PhysicsBench draws compound bodies as one square sized to their bounds, and the scripted run's camera
  framing was set without running it (may need a tweak; numbers unaffected) (#23's note)
- (2 Dec 2026) The physics audit's numbers are Box2D-only; the engine path (PhysicsSystem, Transforms) is unmeasured
  until #23's bench exists and the user runs it (#21's note)
- (2 Dec 2026) ECS checks: `Add`/`AddGet` with 5+ constructor arguments give the call site only through the stack;
  `Create`/`Destroy` find theirs via the .pdb, and under Release's whole-program optimization a call in a lambda can
  show the lambda's caller line (#16's note)
- (2 Dec 2026) The Jobs ImGui panel isn't drawn automatically: a game calls `Jobs::ShowImGui()` from its OnImGui
  (#10's note)
- (2 Dec 2026) madman's Distrib defines DISTRIB, not SANDCASTLE_DISTRIB, so the Jobs ledger functions are declared
  there but missing from the Distrib lib: a call would be a link error (none today) (#10's note)
- (2 Dec 2026) The dev-build error count doesn't show before ImGui's first frame (not on the loading bar); boot
  errors are counted and show on the first frame (#11's note)
- (2 Dec 2026) Vendored `float16_t.hpp` warns C5285 (std trait specializations) on the latest MSVC; left as is
  (#14's note)
- (2 Dec 2026) A component type reached only through the raw `Entity::registry` (not an `Entity` template) isn't
  warmed automatically; the rules say to go through `Entity` (#8's note)
- (2 Dec 2026) #6's live Claude session check wasn't run (headless `claude -p` said "OAuth session expired"); the
  hook commands were run by hand and gave archlint's message (#6's note)
- (2 Dec 2026) The scaffold's `.gitignore` ignores `art/`, so a worktree has no `art/icon.ico`: a full build there
  fails on `app.rc` unless `worktree.json` links `art` (compile_check is fine) (#5's note)
- (2 Dec 2026) The scaffold's `.slnx` points at the engine by absolute path (`{{SANDCASTLE}}/SandCastle/SandCastle.vcxproj`),
  not tested in Visual Studio yet (#5's note)
- (2 Dec 2026) archlint's tests: one run in about 40 ended with an error that never came back (probably Windows
  locking a temp file in the git tests) (#3's note)
- (2 Dec 2026) archlint reads C++ with a brace scanner, not a parser: rare shapes (a constructor's brace initializer
  list in a header, a member right after a nested struct's closing brace) can be misread; none in madman (#3's note)
- (2 Dec 2026) compile_check always adds `/bigobj` (via the CL env var), since madman's DevSys.cpp needs it in
  Debug|x64; only the .obj format changes (#4's note)
- (2 Dec 2026) compile_check hides warnings from outside the project's repo (engine headers when checking a game,
  SDK, STL); `--all-warnings` shows them (#4's note)
- (2 Dec 2026) `rules/threading.md` rules 6 and 7 are today's hand-kept rules, to be replaced when S8 (rule 7) and
  S10 (rule 6) land (#2's note)
