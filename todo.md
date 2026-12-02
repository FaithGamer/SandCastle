# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #8 S8. Threading A: automatic pool warming (engine source) → session 8-pool-warming (autonomous)

## Next up
- #7 S7. The one-click new-project app
  After: #5, #6. From #5: fill `{{GUID}}` inside `{{{GUID}}}` in the .vcxproj with a plain string replace (a regex
  can trip on the triple brace); the copy is made from disk. From #6: the scaffold doesn't ship rule copies or
  settings; run `tools/sync_rules.py` after filling the placeholders, and tell the user to open the new project in
  Claude Code once and accept the trust dialog (settings.json permissions are ignored until then). Effort: medium
- #9 S9. Brainstorm: the job pool and the dev-build ECS checks (B' and C)
  After: #8. A brainstorm with the user, not a worker.
- #10 S10. Threading B' and C (engine source)
  After: #9. Tasks from the brainstorm. Also update `rules/threading.md` rule 6 and `sandcastle.md` hard
  rule 6 (from #2). Effort: high
- #11 S11. (Optional, small) Errors you can't miss in dev builds
  After: #1. Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 done and checked with the user. Effort: low
