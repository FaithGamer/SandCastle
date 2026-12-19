# Brainstorm: 3d-voxel-engine

Topic: could SandCastle get 3D rendering with voxel, physics-based gameplay (like bigpile, today in Unreal 5.9)? The
user's aim: maximum performance, to outperform Unreal and spend the gain on high-fidelity rendering.
Started 2026-12-15.
Closed 2026-12-15 by the user, with no tasks. Reopen it if bigpile's physics brainstorm shows that Unreal is the limit;
"Still to raise" below is where to carry on.

## Facts (read 2026-12-15)

**bigpile** (`C:/dev/bigpile`, Unreal 5.9, own plugin `BigpileVoxel`, about 19,000 lines with tests). 10 cm voxels, sparse 32^3
blocks, greedy meshing, collapse by flood fill, load rule, rubble breaks, crushing impacts, budgets for debris.
Numbers from its `plans/scale-test.md`, `plans/graphics-target.md`, `known.md`, `done.md` (RTX 2060 Super, Ryzen 5900X):
- GPU, 1080p High at ~73 % screen percentage: an EMPTY view costs 5.7-6.2 ms (TSR 2.05, Lumen 1.35, shadows 0.65...).
- 20 towers in view: prepass + base pass about 0.87 ms since the far meshes (#7). Voxels are already cheap to draw.
- The worst frames left are physics steps: 20-80 ms when rubble piles up (Chaos), then collapse applies.
- Chaos's time goes to contacts (constraint gathering, narrow phase), so it follows the moving parts' box count. Hence
  the budgets: 150 moving parts, 12,000 moving boxes, at most 256 coarse boxes a part. These cap the gameplay.
- Breaks and crushes are our own code, off the game thread, under 0.5 ms a frame.
- 20 towers: about 300 MB of Chaos memory, 357 MB of voxels.

**SandCastle**: 2D by design (`project.md`: "a C++ 2D game engine"). OpenGL 4.3-4.6, compute with async readback, job
pool, EnTT, Box2D v3. The renderer is quads in layers. No meshes, depth-lit materials, shadows or 3D culling.
Renderer brainstorm decision (2026-12-05): OpenGL now, Vulkan later as a second backend.

**Outside** (web search 2026-12-15, summaries only, pages not read):
- Box3D exists: Erin Catto's open-source (MIT) 3D engine, forked from Box2D's code, still called alpha. Shapes: hulls,
  capsules, spheres, triangle meshes, height fields. No voxel shape found.
  https://github.com/erincatto/box3d , https://80.lv/articles/box3d-new-open-source-3d-physics-engine
- Jolt is the other candidate. No direct Jolt / Chaos benchmark found: we'd have to measure.
- Teardown's author is building a new voxel engine: Vulkan, hardware ray tracing with intersection shaders instead of
  triangles, 8^3 chunks, own substepping parallel solver.
  https://blog.voxagon.se/2024/12/29/year-summary.html

## Decisions

- 2026-12-15: "outperform Unreal" means more destruction, before a better picture. Physics leads; rendering follows.
- 2026-12-15: the user looks into the physics solutions (Box3D, Jolt, or our own) in a bigpile brainstorm, not here. The
  3D engine question waits for what that finds.

## Ideas open

1. (raised 2026-12-15) The gain over Unreal is in physics first, not in drawing: the voxels cost about 1 ms of GPU, the
   rubble 20-80 ms of CPU. The user agrees on the aim: more destruction.
2. (raised 2026-12-15) The cheap test before any engine: put Box3D or Jolt inside bigpile's plugin, in place of Chaos for
   the fallen parts, and run the same cuts. If that fixes the stalls, the main reason for a new engine shrinks. If it
   doesn't, we learn it early. The physics code would carry over to SandCastle either way. Asked: do that first?
   (The user takes this to a bigpile brainstorm.)
- The ECS as an advantage (the user's idea, 2026-12-15): small today. Unreal's actors are heavy objects, but it also has
  its own ECS (Mass), and the slow part is Chaos's contact solving, which an ECS doesn't touch. It would help with
  creating and removing pieces (bigpile's collapse applies, 1-6 ms) and with thousands of pieces that each run logic.

## Still to raise (most important first)

3. High fidelity is Unreal's strongest side (Lumen, TSR, virtual shadow maps). We'd win only by specialising: everything
   is a voxel, so rays walk the voxel grid directly and there are no triangles. Generic 3D would lose.
4. Hardware ray tracing needs Vulkan (or D3D12): OpenGL has none on every vendor. So 3D may be what starts the Vulkan
   work. The alternative is ray marching in GL compute: works now, slower.
5. Where it lives: a separate 3D renderer sharing the core (jobs, ECS, input, audio, UI), or a new engine? It's not an
   extension of Renderer2D. The two-games rule still holds, and project.md says 2D (the user's file).
6. A prototype with a pass mark: the same tower, the same cut, same PC, numbers side by side with Unreal's. Agree on the
   mark before starting.
7. What we'd lose by leaving Unreal: the editor, asset import, animation, characters, navigation, the Kingdom pack's
   non-voxel look, packaging. Which of those does the game need?
8. Is bigpile the first game on it, or does it ship on Unreal and the new engine serve the next one?
9. Physics made for voxels: contacts straight from voxel data instead of boxes, and tiny rubble on the GPU (looks only,
   no gameplay). That's where going from hundreds of pieces to many thousands would come from.

## Tasks

None yet.

## Open questions

- What did the bigpile brainstorm find on physics? It decides whether a 3D engine is still worth it.
- How much more destruction is the target (moving pieces at once, at 60 fps, on which PC)?
