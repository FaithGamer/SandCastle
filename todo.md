# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
- #1 S1. SandCastle as a CodeSpeak project; engine CLAUDE.md up to date
  After: the user adopted the workflow at the root (no root CLAUDE.md yet, 2 Dec). A first start was stopped with
  no changes; restart fresh. Effort: medium
- #2 S2. The master rules, `SandCastle/rules/`
  After: #1. Effort: high
- #3 S3. `archlint`, `SandCastle/tools/archlint/`
  After: #1 (may run beside #2). Effort: high
- #4 S4. `compile_check.py` and `worktree_setup.py`, `SandCastle/tools/`
  After: #1 (may run beside #2, #3). Effort: medium
- #5 S5. The scaffold moves into SandCastle, `SandCastle/scaffold/`
  After: #2. Effort: high
- #6 S6. `sync_rules.py` and the Claude Code settings, `SandCastle/tools/`
  After: #2, #3, #4. Effort: medium
- #7 S7. The one-click new-project app
  After: #5, #6. Effort: medium
- #8 S8. Threading A: automatic pool warming (engine source)
  After: #1. One engine-source worker at a time. Effort: high
- #9 S9. Brainstorm: the job pool and the dev-build ECS checks (B' and C)
  After: #8. A brainstorm with the user, not a worker.
- #10 S10. Threading B' and C (engine source)
  After: #9. Tasks from the brainstorm. Effort: high
- #11 S11. (Optional, small) Errors you can't miss in dev builds
  After: #1. Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 done and checked with the user. Effort: low
