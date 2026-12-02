# SandCastle: to do

## Handoff
(2 Dec 2026) The workflow was first adopted in the engine folder `SandCastle/` by mistake; the project is the repo
root `C:\dev\SandCastle`. The previous planner moved the CodeSpeak files here and took CodeSpeak's part out of
`SandCastle/CLAUDE.md`. The user re-adopts the workflow at the root in CodeSpeak (makes the root CLAUDE.md) and
starts this planner there.
- #1 was started (session 1-codespeak-setup, `local_1ae05e67-6a80-4626-ab83-adb9547aeef8`) and stopped with no
  changes; it's back at the top of Next up. Restart it with a fresh brief: the CodeSpeak files and the root
  CLAUDE.md are now at the root, as S1 expects. Brief = S1's full text + the Decisions section of
  `brainstorms/sandcastle-project-setup.md`. Effort medium.
- human.md has the madman (M1–M8) and CodeSpeak (C1) hand-offs for the user.
- See planner.md for the leftover worktree.

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress

## Next up
- #1 S1. SandCastle as a CodeSpeak project; engine CLAUDE.md up to date
  After: the user adopted the workflow at the root. Effort: medium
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
