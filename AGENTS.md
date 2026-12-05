# Windows port groundwork

This is a separate, early Windows port project. The co-op mod and installed game
are separate workspaces; changes here must not alter them.

- Keep `upstream/` read-only. It is a pinned public reference checkout, ignored
  by this repository. Its matching-decompilation rules remain authoritative for
  that checkout; Windows-specific work belongs in this repository.
- Do not describe this bootstrap as a playable game, complete decompilation or
  verified retail-compatible PC port. State the exact component executed.
- A user-supplied North American GameCube revision 0 reference is available in
  ignored `orig/G9SE8P/`. Its full-disc hash and eighteen configured input hashes
  were verified. This does not establish a source rebuild or console runtime parity.
- Keep build outputs, local reports, game assets, executables, extracted code,
  proprietary SDKs and credentials outside commits. Use ignored local paths.
- Decoded pixels, full model dumps and render captures contain original asset
  data. Keep these local even when their extension is JSON or PNG.
- Pin upstream commit and source hashes. Preserve attribution and licenses.
- Test real host execution and rendering; distinguish synthetic expectations,
  source observations and retail parity, which is currently unverified.
- Keep `PROGRESS.md` current with every saved checkpoint. It is the user's
  plain-language status page: state what works, what remains, the next milestone
  and the latest verified checks. Keep it short; put detailed dated entries in
  `docs/PROGRESS_LOG.md` and replace, rather than append to, stale status
  lines. Do not invent a whole-game percentage or count the separate co-op
  mod's gameplay as native-port progress.
- Its progress bar is the percentage of checked gates in the fixed 20-gate
  delivery checklist, not a coding-effort estimate. Update the checked count,
  percentage and 20-segment bar together after a gate is integrated and verified.
  Partial work stays unchecked; explain any roadmap scope/denominator change.
- Use 32-bit Windows for the first host target. Handle serialized endian and
  pointer-width contracts explicitly before widening gameplay structures.

## Git

- Do not run `git commit`, `git push`, `git tag`, `git merge`, `git rebase` or
  other commands that write to history or remotes; the user runs them manually.
  Read-only commands (`git status`, `git diff`, `git log`) are fine.
- At a checkpoint, leave the changes in the working tree and give the user a
  `git add` list of the specific files (never `.claude/` or ignored paths) and
  a ready commit message.
