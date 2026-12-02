# SandCastle audit — fix prompts

Each numbered file is a self-contained prompt describing one engine bug to fix.
Lower number = higher priority. Files were generated from a deep audit of the
madman + SandCastle codebase looking for the cause of sporadic crashes at high
entity counts (15k+ horde units).

**Engine location:** `C:/dev/SandCastle/SandCastle/`
**Game location:** `C:/dev/madman/`

## Priority tiers

- **01–06** — Tier 1: directly correlated with the load-related crash symptom.
  Likeliest culprits. Fix first.
- **07–12** — Tier 2: real bugs with smaller crash windows or that require a
  trigger (asset reload, runtime layer swap, etc.).
- **13–17** — Tier 3: latent / lower impact / small bugs.

**Fixed:** 12 and 17A (Box2D v3 port, merge `880e0f1`), and the physics notes 18-25 but 25G (table below).

## How to use one of these as a prompt

Paste the contents of the chosen file into a fresh Claude Code session running
inside `C:/dev/SandCastle/SandCastle/`. Each file is structured to be
self-contained: it cites verified file:line locations, explains the bug,
suggests a fix, and tells the agent what to verify before editing.

## Game-side issues NOT covered here

These were found in `C:/dev/madman/src/` and are handled separately:
- `SpawnerSys` priority race — FIXED in `madman/src/InitSystems.cpp` (push order)
- `DevSys::OnImGui` mutates ECS from the render thread
- `HordeSys::MoveUpdt` NaN check has wrong operator precedence (line 450)
- Various `static auto x = sys(Other);` caches that outlive Systems::Kill

## Audit methodology

Findings were produced by 6 parallel deep-dive agents (renderer threading,
worker/signal primitives, ECS, asset lifetime, UI/physics/input, madman game
systems). The top critical claims were then verified by direct source reads
before being written up. Each file notes whether the cited lines were verified
personally or are agent-reported (mark them as "verify first" in that case).

## Physics audit (#21, 2026-12-02): notes 18-25

A second pass, on the physics module only (`Physics`, `Body`, `Collider`, `PhysicsSystem`, Box2D 3.1.1), asked by
girlfriend, which piles up ~1000 multi-shape burning objects. Findings only, no fixes. Speed numbers come from a
Box2D-only benchmark of girlfriend's real pile (`bench2.exe`) and a behaviour probe (`probe.exe`), kept outside the repo:
`C:/Users/darkc/AppData/Local/Claude-Data/claude_pzs8sxrjxfjjc/side-session-notes/local_6007a652-1334-4567-a4be-84b4d7fb0d51/21-physics-audit/`
(README there: how to build and run them, reference numbers).

Ranked, most important first:

| # | Finding | Kind | Measured | Status |
|---|---|---|---|---|
| 18 | Physics steps at 100 Hz (EngineSettings default 0.01), not 10 Hz | speed | 1000 objects: 143 -> 79 ms of physics per second at 60 Hz (-45%) | fixed #24 (`24c66c3`) |
| 19 | Box2D runs single-threaded; the Jobs pool sits idle | speed | 1.43 -> 0.82 ms a step at 4 workers (1.7x); 8+ workers slower | fixed #25 (`bf6421a`) |
| 20 | Polygon2D makes a shape per triangle; no convex or offset collider | speed + API | same outlines as triangles: 1.43 -> 17.1 ms a step (12x) | fixed #27 (`5562872`) |
| 21 | KinematicBody moved by teleport: no velocity, carries nothing | correctness | probe: platform moves 3, rider moves 0.00 (0.40 with a target transform) | fixed #26 (`899c8aa`) |
| 22 | Teleporting a sleeping DynamicBody leaves it asleep mid-air | correctness | probe: awake after = 0, still at y = 8 | fixed #26 (`899c8aa`) |
| 23 | PhysicsBench emits one-shape bodies only, no scripted run | measurement | contacts 3,070 (hulls) vs 27,700 (boxes) for the same 1000 objects | fixed #23 (`d7da21c`) |
| 24 | PhysicsSystem touches every DynamicBody each step and frame | speed (small) | 0.018 vs 0.008 ms a step with move events: ~1% of the step | fixed #28 (`5afb3ff`) |
| 25 | Small items: entity id by hand, materials not live, units, dead DrawColliders, queries... | API / correctness | queries with a mask: 14.7 -> 8.4 ms per 1000 | fixed #29 (`e30ce19`), but 25G |

18 and 19 together: 1000 objects from 143 to 46 ms of physics per second (3.1x). girlfriend #4's table was measured at
dt 0.1, a step the game never uses (the pile jitters there: 3x the contacts); measure at the real step.

**Sleep (#33):** the bench's 1000-object pile never slept because about half the objects spill out of the sandbox
and fall forever (fixed in the bench), and a pile 1000 deep is one island that a few creeping bodies keep awake
(Box2D: the whole island sleeps or none of it). The sleep threshold already follows the length units. Details at the
end of note 24.

The physics notes overlap in `PhysicsSystem.cpp`, `Body.cpp`, `Collider.cpp`: fix them one at a time.

**Fixed:** 12 (Body move double free) and 17A (Polygon2D AABB) describe the Box2D v2 code and are fixed by the v3
port (merge `880e0f1`, branch `worktree-box2d-v3`); details at the end of 25. 17's other parts are still open.
