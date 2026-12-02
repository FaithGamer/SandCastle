# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #33 Why girlfriend's 1000-hull pile never sleeps (from #28)
  In `PhysicsBenchRun(1000, Hulls)` all 1000 bodies are awake after 10 s, so #28's saving never shows. Suspects:
  still settling, jitter from spawning overlapping bodies at once in a dense pile (the user saw jitter at the end),
  or sleep thresholds wrong at 32 units per meter (Box2D default 0.05 m/s; `b2BodyDef::sleepThreshold`,
  `lengthUnitsPerMeter`). Done when the pile falls asleep in a 30 s run, or the reason is known. Effort: medium · started: [#33 Why the physics pile never sleeps](#local_cd52e36b-2f7d-4a1e-9a08-e929f4e8e604)

## Next up
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
- #29 Physics small items: auto entity id, live SetMaterial, AddCollider guard, units/gravity in EngineSettings,
  working DrawColliders, query filter (note 25). Effort: medium
- #30 Mark audit notes 12 and 17A as fixed in `sandcastle_audit/00_README.md` (or delete them). Effort: low
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
