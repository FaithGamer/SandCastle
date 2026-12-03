# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #40 A "session data" case in the Data-scope rule (the user, after #38)
  A third sanctioned manual case: CreateData/DeleteData on an explicit event (new game, quit to menu, level load),
  never in a Push* Enter/Exit handler, with a comment; for Data that survives leaving a scope and coming back. In
  rules/systems.md, sandcastle.md hard rule 8, PATTERNS.md; archlint data-scope lets it through. madman untouched.
  Effort: low · started: [#40 Session data in the Data-scope rule](#local_b91abf03-d4fd-4b6a-aac2-0fd586294004)

## Next up
Physics fixes from #21's audit (`SandCastle/sandcastle_audit/18`-`25`; girlfriend's request). One at a time: the
physics files overlap. Each measured before/after on the same benchmark.
Baseline (the user, 2 Dec, main before #24, Release|x64, `PhysicsBenchRun(1000, PhysicsBenchShape::Hulls)`, dt 0.01,
sub 4): box2d step avg 2.035 / p95 3.792 / peak 17.077 ms; engine fixed avg 2.093 ms/frame; snapshot 0.056 ms;
transform sync 0.046 ms; per sim-second box2d 203.5 ms, engine path 328.4 ms; 3026 contacts, 1000 awake.
After #24 (60 Hz default): box2d 109.0 ms per sim-second. After #25 (4 workers): 83.2 ms. After #27: Hulls 71 ms; Polygon2D 534 -> 73 ms.
Requests from girlfriend (3 Dec). Engine-source items one at a time.
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
