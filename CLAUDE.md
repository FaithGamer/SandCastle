# SandCastle

This repo is the SandCastle engine (C++ 2D game engine, in `SandCastle/`) plus what every SandCastle game shares:
the master rules (`rules/`), the new-project scaffold (`scaffold/`) and the tools (`tools/`), all at the repo root.

The scaffold is a game with placeholders, filled when a project is made from it (in file names and contents):
`{{PROJECT}}` (the name), `{{GUID}}` (a new GUID, no braces), `{{SANDCASTLE}}` (this repo's root, a Windows path).
Its `art/icon.ico` is force-added: the scaffold's own `.gitignore` ignores `art/`.
A new game is made from it by `New SandCastle Project.pyw` (double-click; the steps are in `tools/new_project.py`).

Games that use it (each in its own repo):
- **madman**, `C:/dev/madman`: public.
- **girlfriend**, `C:/dev/girlfriend`: new.

**The two-games rule:** engine changes add to the API and must keep every game building. A breaking change is the
user's decision. Game workers never edit this repo: they ask for the engine change, and this project's planner
schedules it.

What the project is and where it's going: `project.md`. The engine index follows.

@SandCastle/CLAUDE.md

<!-- codespeak-workflow start: CodeSpeak keeps this part up to date on restart, so your own lines go outside it -->
## The CodeSpeak workflow

This project uses the CodeSpeak workflow. Each session has one role, with its rules in a skill:
- **Planner** (`/codespeak-planner`, one per project): keeps the to-do list and starts workers. Never codes.
- **Brainstorm** (`/codespeak-brainstorm`): thinks one topic through with the user.
- **Worker** (`/codespeak-worker`): builds one task in its own worktree, merges it, reports in its own session. Its
  open questions stay there too: the user answers them in that session.

**The project files:**
- `project.md`: what the project is. It's the user's file: agents read it, and edit it only when the user asks.
- `todo.md`: in progress, next up. Only the planner writes it.
- `done.md`: what was done, when and why, newest first. Only the planner writes it. Read it only when needed.
- `qa.md`: things for the user to try, from workers' notes, newest first. Only the planner writes it.
- `human.md`: tasks for the user that aren't trying something and that Claude can't do (make an asset, get a key, OK a
  cleanup), from workers' notes. Only the planner writes it.
- `mytodo.md`: the user's own to-do. No agent writes it unless the user asks; agents rarely read it.
- `brainstorms/<topic>.md`: one per brainstorm, written by that brainstorm.
- The inbox, `~/.codespeak/projects/SandCastle/inbox/` (outside the repo): workers leave a short filing note there
  (their report is their last message, in their own session), brainstorms their reports; the planner empties it.
  CodeSpeak leaves notes there too ("#N failed: …") and keeps the user's marks on qa.md and human.md
  items in `marks.json` next to the inbox. Other projects' planners leave their requests and replies there.
- **Other projects:** a session never changes another project's code or files, not even a small fix. Work needed there
  goes to that project's planner as a request (the planner sends it; a worker puts it in its note's follow-up tasks).
<!-- codespeak-workflow end -->

**Workers at once:** at most 2.

**Worktrees:** what a worker sets up in its worktree, and how to run the tests. Links are Windows junctions. From Git
Bash, `MSYS_NO_PATHCONV=1` and the quotes are needed (otherwise bash turns `/c` and `/J` into paths and eats the
backslashes): `MSYS_NO_PATHCONV=1 cmd /c 'mklink /J <link> <target>'`, and to remove only the link,
`MSYS_NO_PATHCONV=1 cmd /c 'rmdir <link>'`. From PowerShell or cmd, the plain `cmd /c mklink /J <link> <target>`.
- Nothing to link: every folder a worker needs is in git (stb is vendored: only `stb_image.h`, `stb_image_write.h` and its LICENSE).
- Engine-source tasks (anything under `SandCastle/`): one worker at a time.
