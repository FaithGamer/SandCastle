# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #68 A root canvas that lets clicks through (`2026-12-12-1100-request-girlfriend-hud-click-through.md`)
  Mark a root canvas display-only (a flag on `Ui::Begin` or the canvas context) so the mouse over it never counts as
  "over UI": left clicks pressed or released over it reach `Inputs` as on empty screen. girlfriend's small HUD bars
  swallow grabs today. Done when such a canvas draws as before and clicks go through, with a /// @brief. Effort: low

## Next up
Requests from girlfriend. Engine-source items one at a time.
- #69 Doc/behaviour mismatches: z-sort default, Window::SetVsync (`2026-12-13-1402-request-girlfriend-engine-doc-bugs.md`)
  (1) Z-sort is on for every layer, but Renderer2D.h:107-113 and RENDERING.md say off by default: make them agree
  (changing the default changes how games draw: the user's call, so ask in the report if code is the fix you'd pick;
  else fix the docs). (2) Window::SetVsync tests SDL3's bool SDL_GL_SetSwapInterval as SDL2's int and runs on the
  caller's thread, not the render thread that owns the context: make it work from any thread. Effort: low
- #70 GL errors in Release, driver limits in the log (`2026-12-13-1401-request-girlfriend-gl-diagnostics.md`)
  (1) A cheap glGetError check per frame or per pass behind a dev flag in Release, each distinct error logged once.
  (2) Log at startup GL_MAX_TEXTURE_SIZE, compute work group counts/sizes, image units, SSBO bindings and block size,
  compute shared memory. For girlfriend's Steam Deck fire bug (Mesa RADV). Done when a forced bad dispatch logs in
  Release with the flag on, and the log shows the limits at start. Effort: medium
- #71 Profiling hooks for a frame view (`2026-12-13-1400-request-girlfriend-profiling-hooks.md`)
  (1) Jobs: each job's run time by name per frame (summed over threads), the pool's busy share, and the waiting
  thread (main/render/pool) on each wait-ledger entry (e.g. `DrainRuns`). (2) Render thread: split "cpu_render" into
  its own work and `SDL_GL_SwapWindow`, and time `ComputeRuntime::PollReadbacks`. (3) StateMachine updates timed per
  owning system in `Systems::GetProfiles` (or a sibling), update/fixed/late. (4) A thread-safe getter for the frame
  clocks (`Profiling::clocks` is written by the render thread). Each with a /// @brief; may land one at a time. All
  dev-build only, no Distrib cost. Effort: high
- #72 Weak-GPU costs: blocking texture sync, particle pools by capacity (`2026-12-13-1403-request-girlfriend-weak-gpu-stalls.md`)
  (1) A dispatch binding a Texture updated this frame blocks the render thread on glClientWaitSync with no timeout
  (Compute.cpp:1181, Texture.cpp:513-518): use a GPU-side wait (glWaitSync) or a fence checked later. (2) GPU particle
  pools update and draw every slot each frame (GpuParticleSystem.cpp:531-597): make the cost follow the live count
  (indirect draw over a compacted list, or a live-count bound). Each measured before and after. Effort: high
