# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
- #10 S10a. The job pool, `Jobs` (engine source)
  Full task text: section "Tasks for S10" of `brainstorms/jobs-and-ecs-checks.md` (S10a); brief = that task + the
  note's "The API (settled)" and "Decisions" sections + the setup plan's Decisions. Zero cost in Distrib/Demo; nothing
  removed from the engine API; madman compiles unchanged. Effort: high
- #16 S10b. The dev-build ECS checks, `SC_ECS_CHECKS` (engine source)
  After: #10. Full task text: same note, S10b (includes `rules/threading.md` rule 6 replaced, rule D's crash-only
  line, and `sandcastle.md` hard rule 6, from #2). Prove zero cost in Distrib like S8. Effort: high
- #12 S12. Retire `C:\dev\template`
  After: #7 done and checked with the user: waiting for the user to try #7 (qa.md). Effort: low
