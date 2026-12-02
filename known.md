# SandCastle: known flaws

Known and not being fixed now, newest first. Only the planner writes this file.

- (2 Dec 2026) compile_check always adds `/bigobj` (via the CL env var), since madman's DevSys.cpp needs it in
  Debug|x64; only the .obj format changes (#4's note)
- (2 Dec 2026) compile_check hides warnings from outside the project's repo (engine headers when checking a game,
  SDK, STL); `--all-warnings` shows them (#4's note)
- (2 Dec 2026) `rules/threading.md` rules 6 and 7 are today's hand-kept rules, to be replaced when S8 (rule 7) and
  S10 (rule 6) land (#2's note)
