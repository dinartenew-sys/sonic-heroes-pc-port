# Active Windows port work

The user's standing request is to keep advancing this separate port until the
app's credit/usage limit stops the run. Do not claim to know the credit balance,
do not purchase credits, and do not stop merely because a milestone is saved.
The active thread goal records this request. Continue with tested increments
and push source/progress to the existing private repository.

Workspace: `C:\Users\dinar\SonicHeroesPCPort`.
Co-op workspace: `C:\Users\dinar\HeroesStoryCoop`, managed separately; do not edit it.
Private remote: `dinartenew-sys/sonic-heroes-pc-port`, local branch
`port/windows-bootstrap-20261116`, tracking `origin/main`.

Original RVZ/extraction are ignored under `orig/G9SE8P/`; they passed the known
whole-disc hash and all eighteen configured input hashes. Upstream stays clean,
read-only and pinned in `upstream.lock.json`. Never commit assets, expanded
resources, model dumps, captured images or tool binaries.

At milestone 0.6, math, resource, texture, static-model, authored-scene and
archive components execute on Windows. A fresh staged-source export at
`local/checkpoint-0.6/` passed ten CTest groups. Actual archive comparison
reports under `build/archive-validation/` cover 198 entries with no differences.
See STATUS.md for earlier actual GPU evidence and scope limits.

Current milestone 0.7 completes the portable non-native world reader and
`--world`, `--world-textures`, `--world-self-test` modes. The current managed
build passes twelve groups and 42 world checks. Actual source-data/GPU validation
was rerun on 18 November 2026. The selected candidate is
`build/world-validation/s01-ons-10.bsp` (s01.one entry55), with
`orig/G9SE8P/disc/files/textures/s01.txd`. It has 1,292 vertices/triangles,
eleven leaves and ten planes. Nine leaves are empty. Triangle records differ
from DFF: material/a/b/c as four u16s. Native RG1 resources need another path.

Use `scripts/build-windows.ps1 -BuildDirectory <root>/build/managed-win32` for
the current environment. It defaults to one worker and disables node reuse.
The original parallel build was stopped after an independent one-worker build
passed. No restart was inferred merely from an observation timeout.

Python in C:\Python315 is incomplete here. `scripts/get-python.ps1` provisions
and verifies official embedded Python3.15.2 locally; `invoke-python.ps1` supplies
the trusted script import directory. Reference validation wrappers use it.
Session write/network access for the port folder was granted through the client;
child agents may still need to stage source files beneath Documents\Codex for
root to copy. Do not request the same permission again unnecessarily.

Milestone 0.8 integrated the sparse SET reader, inspector, 36 authored checks
and independent Python oracle. All thirteen groups pass. All seven Seaside
variants match every active field and round-trip all 135,168 bytes each.
`scripts/validate-set.ps1 -BuildDirectory build/managed-win32` reproduces the
comparisons. No original object behavior or runtime selection is implemented.

Milestone 0.9 integrates native worlds with explicit inspector/host `--native`
selection. All fifteen CTest groups pass, including 202 native checks and a
native GPU fixture. Actual inspector dumps for all63 Seaside RG1s match the
unchanged constrained external NativeDataGC constructor on 84,076 oriented
triangles and exact attribute bits/material IDs. Local reports belong under
`build/native-world-validation/`. Minimal and larger resources pass WARP;
the minimal resource also completed120 RTX5080frames. The host draws both sides
and does not implement original effects/visibility/collision/gameplay.

The next scene-parser extension is staged by an agent under
`Documents\Codex\world-scene-staging`. It adds explicit native/portable resource
kinds in authored version2 manifests; root owns renderer integration and GPU
evidence. Copy only authored source/test/doc files, never originals/captures.

Local commit `3d9b0f5` saves milestone 0.7. Push failed: `gh auth status` reports
invalid credentials and the connected GitHub app returned 404 for this private
repository. Preserve local commits and pending upload; do not claim remote sync.
Root now has specific Git metadata write access as well as project writes.
Milestone0.8 is saved locally as `9eaafcb`; neither checkpoint is remotely synced.

The stage audit and independent reference agent also identified source SET
records and resource variants. Preserve hypotheses about runtime selection;
do not present an authored layout or world subset as the original stage boot.
