# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #5 S5. The scaffold moves into SandCastle, `scaffold/` (repo root) → session 5-scaffold (autonomous)

## Next up
- #13 Rules: say what archlint allows (from #3)
  `rules/systems.md` should say `Signal<...>` members on a GameSys are allowed (lifetime events, as the template's
  ARCHITECTURE.md says), `Assets::Get<Textual>` may be called anywhere, and `Init*.cpp` may fetch assets: archlint
  allows all three by default (`member_types_allowed`, `assets_get_types_allowed`, `exempt`). Effort: low
- #6 S6. `sync_rules.py` and the Claude Code settings, `tools/` (repo root)
  After: #2, #3, #4. From #2: the "this is a copy" line goes after the `paths:` frontmatter, not on line 1
  (only `sandcastle.md`, which has none, takes it on line 1). From #3: archlint accepts a copy with exactly one
  extra line anywhere; the hook commands are in `tools/archlint/README.md`. Effort: medium
- #7 S7. The one-click new-project app
  After: #5, #6. Effort: medium
- #8 S8. Threading A: automatic pool warming (engine source)
  After: #1. One engine-source worker at a time. Also update `rules/threading.md` rule 7 and `sandcastle.md`
  hard rule 7 (from #2). Effort: high
- #9 S9. Brainstorm: the job pool and the dev-build ECS checks (B' and C)
  After: #8. A brainstorm with the user, not a worker.
- #10 S10. Threading B' and C (engine source)
  After: #9. Tasks from the brainstorm. Also update `rules/threading.md` rule 6 and `sandcastle.md` hard
  rule 6 (from #2). Effort: high
- #11 S11. (Optional, small) Errors you can't miss in dev builds
  After: #1. Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 done and checked with the user. Effort: low
