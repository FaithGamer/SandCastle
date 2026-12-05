# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #54 A compute dispatch samples an offscreen layer (`2026-12-05-1450-request-girlfriend-layer-in-compute.md`)
  Bind an offscreen layer's colour texture in a ComputeDispatch (or a getter giving it as a handle a dispatch can
  sample), the frame's layer content as documented (before or after the game's dispatches). Nice to have:
  AddOffscreenLayer with a fixed width and height. Blocks girlfriend's gas flames (inject pass skipped). Effort: medium · started: [#54 Compute samples an offscreen layer](#local_71f54eba-ee08-42b7-910b-66e032e72ce5)
- #55 archlint glsl-reserved goes by the shader's #version (`2026-12-05-1451-request-girlfriend-archlint-glsl-version.md`)
  No flag for GLSL 4.20+ keywords (readonly, writeonly, image2D, uimage2D, buffer, shared, coherent...) used as
  keywords in a #version 420+ shader. Done when a #version 430 .comp with image load/store and SSBOs passes, and
  girlfriend can drop its baseline entries. Tools only. Effort: low · started: [#55 archlint glsl-reserved by #version](#local_6b8da507-9eac-46de-bdd3-d43dd7cdb1ec)

## Next up
Requests from girlfriend (3-4 Dec). Engine-source items one at a time.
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
