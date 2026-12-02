---
paths:
  - "assets/balance/**"
---

# Balance files

`assets/balance/*.json` hold every tuning number of the game. Each loads at startup; a JSON error is logged.

- **Numbers live only here.** Never copy a value into code, a header comment, a feature note or CLAUDE.md: name its
  key instead (`chargeSpeed` in `whale.json`). A copied value goes stale the next time someone tunes it.
- **Variants are arrays.** A file with N variants of one thing (laser types, enemy kinds) holds them in a JSON array.
  The code loads them in array order: **array order = the variant's `int` index**. Moving or inserting an entry
  changes the index of every entry after it, so check what refers to those indices (saves, other balance files, code
  that resolves an `id`) before reordering.
- **`id` = the texture / anim name** (lowercase, no extension: `"laser1"` for `laser1.png`). The code resolves the
  sprite from it, so renaming an `id` means renaming the asset too.
- A new field: add it to the template struct on the Asset and read it in the system's loader, with a default for
  entries that don't set it.
- The engine logs a missing sprite, texture or anim: after editing, check `logfile.txt` at the next run.
