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

Earlier milestone 0.7 completed the portable non-native world reader and
`--world`, `--world-textures`, `--world-self-test` modes. The current managed
build passes twelve groups and 42 world checks. Actual source-data/GPU validation
was rerun on 18 November 2026. The selected candidate is
`build/world-validation/s01-ons-10.bsp` (s01.one entry55), with
`orig/G9SE8P/disc/files/textures/s01.txd`. It has 1,292 vertices/triangles,
eleven leaves and ten planes. Nine leaves are empty. Triangle records differ
from DFF: material/a/b/c as four u16s. Native RG1 resources use the separate
path added in milestone 0.9 below.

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

Milestone0.10 integrates version2 resource scenes plus shared immutable CPU/GPU
RGBA payloads. All18CTest groups pass,73checks per generated scene fixture,
22imagepool checks. The default54-resource Seaside overview (52native/2portable)
has85,112vertices/84,086triangles; WARP confirms23resource contributions and
42unique textureuploads/9,011,456bytes for433bindings. RTX5080 ran120frames and
capture was inspected. Eleven DN resources are omitted by explicit preview
selection because their overlapping sky shells hide the level from the host
orbit camera. They contain other geometry too; do not claim original visibility.
All65resources load within9,797,888unique bytes, but the complete collection's
contribution test fails as expected from the shells. Failed local reports kept.

`scripts/validate-world-scene.ps1 -BuildDirectory build/managed-win32 -Hardware`
reproduces the selected view. Native0.9 is saved as `b225aec`. The pool changes the meaning
of verified upload bytes to unique payloads, described in IMAGE_POOL.md.

Current milestone 0.11 adds the bounded collision reader, inspector and diagnostic
preview. Full integrated build passed 21 groups with 363 collision checks, then
16 isolated alignment/order cases brought the targeted suite to 379 passing.
Eleven host option checks passed, including hard-link input aliases and absent
case-only outputs. All three original collision files match an independent
Python reader on every field and byte. Main counts: 8,313 positions, 15,048
polygons, 22,369 nodes, 83,457 references; tree union15,046. All stored polygons
are previewed. All three pass WARP and RTX5080 120-frame runs. Main capture
inspected. `scripts/validate-collision.ps1 -BuildDirectory build/managed-win32
-Hardware` reproduces the actual-data checks. Raw bytes/dumps stay ignored.

Next: original collision math/query execution. The source audit is staged under
Documents\Codex\collision-query-readiness-staging; do not assume the complete
reconstructed traversal is portable or defined. It contains an explicit
uninitialized-Y store in GetNextNeighborNode, and compiler-specific section
attributes need a host boundary. Static diagnostics implement no physics.
The earlier SET-object mapping audit remains unfinished. Worker quota errors
were temporary: fresh collision agents made verified progress on this resume.

The user fixed terminal GitHub login and pushed the four saved checkpoints;
remote main was directly verified at `aaa4127426b3844a363703f321347af08992f225`
(milestone0.10). They then granted the connected GitHub app private repository
access. Read/write was verified by posting the existing README blob and obtaining
the identical SHA; no branch/file changed in that test. Native `gh` still cannot
retrieve its stored Windows token, so use connected GitHub APIs for publishing.
Root has project/Git metadata write access; children stage source under Documents.
The checkpoint helper preserves exact staged blob/tree bytes, checks remote
commit metadata against its SHA, and adopts the published commit locally without
resetting source files. See GITHUB_CHECKPOINTS.md once integrated.

The stage audit and independent reference agent also identified source SET
records and resource variants. Preserve hypotheses about runtime selection;
do not present an authored layout or world subset as the original stage boot.
