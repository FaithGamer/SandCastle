# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #43 Art layers follow pxZoom below 1 and stay legible far out; Camera::SnapPxZoom
  (`2026-12-04-0110-request-girlfriend-art-layers-unzoom.md`, `2026-12-04-0111-request-girlfriend-snap-pxzoom.md`,
  `2026-12-06-1216-request-girlfriend-art-layers-zoomed-out.md`)
  Art layers (#37's AddArtLayer) follow the camera's pxZoom (pxStep / pxZoom rows), crisp at pxZoom 2/3. A const
  `Camera::SnapPxZoom(float)` and a documented way to set an unsnapped zoom while easing between steps. Below zoom 1
  art layers drop texels: add an option to render them at one pixel per world unit or a smoothed downsample.
  girlfriend's zoom now goes to 0.215 (~4.65 world units per art pixel). Done when the character drawn at zoom 0.215
  shows no dropped pixels and its outline doesn't flicker as the camera pans. Effort: medium
- #57 Scaffold vcxproj compiles on all cores (`2026-12-05-1640-request-girlfriend-scaffold-mp.md`)
  Not engine source. Add `<MultiProcessorCompilation>true</MultiProcessorCompilation>` to every configuration's ClCompile
  in `scaffold/{{PROJECT}}.vcxproj` (SandCastle.vcxproj has it). Done when a project made by new_project.py compiles in
  parallel (/MP in every configuration). girlfriend fixes its own copy. Effort: low

## Next up
Requests from girlfriend (3-6 Dec). Engine-source items one at a time.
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
- #50 Engine Ui ignores clicks on an ImGui window (from #42's note)
  Ui::OnEvent isn't gated: a click on an ImGui window still presses a UiBtn underneath. Gate it like #42's InputMap
  (dev builds only). Done when a click on an ImGui window doesn't press a UiBtn underneath. Effort: low
- #56 A GPU timer per compute dispatch label (`2026-12-05-1455-request-girlfriend-compute-gpu-timer.md`)
  A label on ComputeDispatch (or a begin/end scope) whose GPU time is summed into a GpuProfiler section ("compute
  <label>"). girlfriend runs two sims a frame (air, flame gas) and can't tell their costs apart. Done when
  Renderer2D::GetGpuProfile lists one section per dispatch label, with its GPU time. Effort: medium
- #58 Compute writes a Texture sprites draw; partial readbacks (`2026-12-06-1215-request-girlfriend-compute-to-sprite.md`)
  1. A compute dispatch writes into a `Texture` the sprite batcher binds (or a storage texture usable as a batch
  texture), so sprites on atlas pages are painted on the GPU in place, no copy. 2. An async readback of a rect of a
  compute texture returns only that rect. girlfriend's GPU burn (#140) reads ~2 MB a frame and uses a few rows.
  Done when both work, with a test in Tests/. Effort: high
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
