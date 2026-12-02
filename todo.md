# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #34 Destroy the Box2D world at shutdown (audit 25G): Physics::Kill after the registry is cleared. Harmless today.
  From #29's note. Effort: low · started: [#34 Destroy the Box2D world at shutdown](#local_01a2f784-1e87-4db1-b877-64e620f35f5b)
- #30 Mark audit notes 12 and 17A as fixed in `sandcastle_audit/00_README.md` (or delete them). Effort: low · started: [#30 Mark audit notes 12 and 17A fixed](#local_2939077e-8a03-4e7f-85ac-d2dc72e8e70d)

## Next up
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
