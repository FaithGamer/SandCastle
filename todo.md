# SandCastle: to do

Only the planner writes this file. Only what's to do, about 80 lines at most: finished items move to done.md, "to try"
steps into qa.md, flaws left as they are into known.md, the planner's notes into planner.md.

rules/, scaffold/, tools/ live at the repo root, not in `SandCastle/` (user's choice in #1); the brainstorm's
S-texts still say `SandCastle/...`.

Source of S1–S12: `C:\dev\SandCastle\brainstorms\sandcastle-project-setup.md` (full text of each task there). A
worker's brief is its task's full text plus that file's Decisions section. Engine-source tasks: one worker at a time.

## In progress
- #66 Add or reload Textual keys at run time (`2026-12-10-2125-request-girlfriend-textual-runtime-keys.md`)
  A way to add a Textual key or reload a textual file while the game runs: e.g. `Assets::SetTextual(lang, key, value)`,
  or `.textual` files included in `Assets::HotReload` (F5 skips them today). girlfriend's dev tech tab writes new cells
  into en_tech.textual and can't show them until a restart. Done when a key written at run time is found by
  `Assets::HasTextual` / `Get<Textual>` in its language, with a /// @brief. Effort: medium

## Next up
Requests from girlfriend. Engine-source items one at a time.
- #67 Sprite export tool: a KeepData checkbox, default set at compile time (the user, 11 Dec)
  In `ShowSpriteExport()` (`SandCastle/src/Tools/SpriteExport.cpp`), add a checkbox for the exported `.texture`'s
  KeepData (today: kept from an existing .texture, else true), and a compile-time config (a preprocessor define a
  game sets) that makes the checkbox start checked; without it, it starts unchecked. Done when the checkbox sets
  KeepData in the written .texture, the define is documented (`/// @brief`, docs/BUILD.md defines table). Effort: low
