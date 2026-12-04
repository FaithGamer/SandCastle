# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #41 Small engine bugs (girlfriend's requests, all in `~/.codespeak/projects/SandCastle/inbox/processed/`)
  - `2026-12-03-1710-request-girlfriend-float-array-uniforms.md`: Material::Bind never uploads float arrays, so
    SetFloatArray never reaches the shader.
  - `2026-12-04-1320-request-girlfriend-white-texture.md`: Renderer2D's white texture has GL id 0, so quads tinted on
    GetWhiteTextureId() (and batch slot 0) draw black. Make it a real 1x1 white texture.
  - `2026-12-04-1110-request-girlfriend-systems-get-pending.md`: Systems::Get<T>() on a pending or missing system reads
    past the map in Release/Distrib; HasSystem misses bare systems (check m_allSystems).
  - `2026-12-04-1435-request-girlfriend-sprite-export-keepdata.md`: SpriteExport's WriteTextureFile always writes
    "KeepData": false; keep the existing file's value.
  Reply to girlfriend for each. Effort: medium · started: [#41 Small engine bugs from girlfriend](#local_005942a0-f256-44b1-88de-d7aafe1ec143)
- #44 archlint runs a game's own check scripts (`2026-12-04-1105-request-girlfriend-archlint-game-checks.md`)
  A game's archlint.json names scripts that archlint runs with --changed and reports like its own checks (a failing
  script must not block every session). Tools only. Effort: medium · started: [#44 archlint runs a game's own checks](#local_f527d4be-7d5a-4a47-aed8-13e459209f7d)

## Next up
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
Requests from girlfriend (3 Dec). Engine-source items one at a time.
Requests from girlfriend (3-4 Dec). Engine-source items one at a time; madman must never need a change (the user).
- #46 GPU particles ride a wind texture (`2026-12-04-1615-request-girlfriend-wind-texture.md`)
  A GPU particle pool takes a 2D velocity texture (world rect + texture, RG = velocity, times a per-pool factor) the
  game updates each air tick. Done when a constant rightward texture drifts particles right and a zero one changes
  nothing. Effort: medium · first after #41 (the user: more important)
- #42 ImGui input capture (`2026-12-03-1935-request-girlfriend-imgui-input-capture.md`)
  InputMap::SetPassThroughImGui is never read: maps without pass-through skip mouse presses when ImGui wants the mouse
  and key presses when it wants the keyboard (releases go through). Done when a game needs no gate of its own. Dev
  builds only; madman must not need a change. Effort: medium
- #43 Art layers follow pxZoom below 1; Camera::SnapPxZoom (`2026-12-04-0110-request-girlfriend-art-layers-unzoom.md`,
  `2026-12-04-0111-request-girlfriend-snap-pxzoom.md`)
  Art layers (#37's AddArtLayer) follow the camera's pxZoom (pxStep / pxZoom rows), crisp at pxZoom 2/3. A const
  `Camera::SnapPxZoom(float)` and a documented way to set an unsnapped zoom while easing between steps. Effort: medium
- #45 A compositor can read the layers below it (`2026-12-03-1711-request-girlfriend-compositor-reads-below.md`)
  An art layer's compositor samples the frame composited so far (like BindLayerDepth), for a heat haze. Not urgent.
  Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
