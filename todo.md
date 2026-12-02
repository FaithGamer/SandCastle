# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
- #20 Rules: OnImGui runs on the render thread (request from girlfriend, reply to its inbox when merged)
  `rules/threading.md` rule 6 and the ECS check text speak only of EcsReader jobs, but the check fires for any
  structural change off the main thread, and `System::OnImGui` runs on the render thread. Add to `threading.md` (and
  `ui.md` / `systems.md` where it fits): "OnImGui runs on the render thread: never create/destroy/add/remove from it;
  queue the request and apply it in Update." Done when the rule text says so (games get it via sync_rules).
  Effort: low
- #21 Physics module audit, then fixes (request from girlfriend, reply to its inbox when the fix tasks are queued)
  Step 1 (this item): read-and-measure audit, no fixes: Physics, Body, Collider, PhysicsSystem and their Box2D 3.1
  wrapping; a ranked findings list (severity, evidence, benchmark numbers for speed items) in
  `SandCastle/sandcastle_audit/` like the notes there. Step 2: the planner turns the findings into fix tasks, one at
  a time (physics files overlap), each measured before/after on the same benchmark. Heavy changes OK (user's
  decision: only girlfriend uses physics; madman doesn't). Leads, tools and numbers: girlfriend's request,
  `inbox/processed/2026-12-02-2012-request-girlfriend-physics-audit.md`. Effort: high
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user: #17 fixed the one problem; waiting for the user to retry #7/#17 (qa.md).
  Effort: low
