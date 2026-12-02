# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #16 S10b. The dev-build ECS checks, `SC_ECS_CHECKS` (engine source) → session 16-ecs-checks (autonomous)

## Next up
- #17 New projects open in Visual Studio 2022, not the latest (from the user's try of #7)
  The user made a project with `New SandCastle Project.pyw`: its solution opened as Visual Studio 2022. Want: the
  whole toolchain on the latest Visual Studio (VS 18) and its build tools. Found: the scaffold's .vcxproj already
  uses v145; the engine `SandCastle/SandCastle.vcxproj` mixes v143 (4 configs) and v145; the root `SandCastle.sln`
  says VisualStudioVersion 17. Check why the new .slnx opens in VS 2022 (the .slnx, the engine project it includes,
  the file association), move the engine, Tests, root solution and scaffold to the latest toolset, and have the
  new-project app produce a solution that opens in the latest VS. madman must keep building (tell the user if
  madman needs its own change: madman's planner). After: #16 (it edits the engine .vcxproj too). Effort: medium
- #12 S12. Retire `C:\dev\template`
  After: #7 checked with the user (tried: one problem, #17) and #17. Effort: low
