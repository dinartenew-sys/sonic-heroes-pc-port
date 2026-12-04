# Independent point-to-leaf lookup comparison

`HeroesCollisionTreeQuery` initializes the checked Win32 native tree from one
serialized `.cl` file, then calls its reconstructed original X/Z node lookup
and center calculation for a bounded text batch. The independent Python oracle
derives half-open leaf regions from the serialized tree and classifies each
query against those regions. It does not call the C++ tree, read its dump, or
reuse its point-descent algorithm to compute expectations.

This executes only original point-to-leaf selection and X/Z center calculation.
It does not execute line/sphere traversal, collision response, surface filters,
object registration, player movement, or a playable game. Original GameCube
floating-point and retail numerical parity remain unverified.

## Pinned source and ownership boundary

The selected source is `Jovinull/sonicheroes` commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`,
[`src/game/octree.cpp`](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octree.cpp),
Git blob `3a7edf329a28854e96e67e0642fc1c505bb23472`, normalized SHA-256
`37b6dc5c298b0270f63a05e1efcb815d610f87fd7784035574af91585f6578fe`.
Its layout header has Git blob `bfbeada0ced82d4d2d89b8a5bed0214f0f094c87`.
The oracle verifies the source hash before original-data generation/execution.
The integrated CMake build separately verifies its clean upstream pin and
configured normalized source hashes.

The production bridge first decodes the entire serialized resource through the
bounded reader. It then creates owned native arrays, a native header, compact
reference words or genuine external U16 lists, and real allocator callbacks.
The original constructor/destructor own their allocated header and flag buffers.
No original serialized offset is directly cast to a live pointer. Returned node
metadata includes the original serialized `raw_reference_word`; native pointer
values do not escape in the report. Native ownership and allocation-failure
behavior are separate authored bridge tests.

## Original selection behavior and independent construction

The original constructor clears the low twelve bits of the float32 root-length
word. The bridge and oracle retain the raw serialized value separately from
that effective length. The oracle explicitly rounds each multiplication,
addition, subtraction and division to binary32 at the original scalar float
boundaries; it does not compare with an approximate world-unit tolerance.

For each node, the oracle computes its X/Z split using the effective length,
root minimum, initialized half-length at the node's depth, and serialized grid
coordinates. Starting from an unbounded X/Z plane, it clips each parent's region
into four disjoint children. Lower X/Z children have open upper boundaries;
upper X/Z children have closed lower boundaries. The selected leaf is the unique
half-open region containing the query point. This construction has a different
control flow from descending one child pointer per point.

Equality therefore selects the upper X/Z child, matching the original `>=`
tests. Finite points outside the root square still select edge leaves; no
invented root-bound rejection or clamping is applied. Y does not participate in
selection. Original `GetCenterPosition` writes X and Z only, so the host initializes
the output and copies the query's Y component explicitly. The oracle checks
that host policy separately along with exact rounded X/Z values.

The independent big-endian reader comes from
`tests/reference_collision_oracle.py`; the tree comparison never obtains its
expected metadata from C++ output. That parser has an explicit 16 MiB source
budget, narrower than the production reader's default 64 MiB. The tree oracle
also rejects node depths beyond the initialized header depth and invalid masked
root metadata. See `COLLISION_REFERENCE.md` for serialization evidence.

## Bounded CLI and report

The manifest is UTF-8 text, optionally beginning with a BOM, with `#` comments
and empty lines supported:

```text
heroes_collision_tree_queries 1
point "authored-example" 0 1 0
```

This is authored format documentation, not a point promised to select any
particular original node. Every record requires a unique quoted identifier of
1..128 UTF-8 bytes without ASCII control characters and exactly three complete
finite float32 numeric tokens. Unknown/repeated options, unquoted identifiers,
extra components, malformed UTF-8 and incomplete records fail. Each manifest is
limited to 1 MiB and 1..256 queries. Original geometry component bounds from the
segment primitive are not imposed on finite point lookups, which do not perform
arithmetic on the point components.

```powershell
build/managed-win32/Release/HeroesCollisionTreeQuery.exe --input orig/G9SE8P/disc/files/collisions/s01.cl --queries build/collision-tree-validation/s01/batch-000/queries.queries --report build/collision-tree-validation/s01/batch-000/results.json
```

The JSON root contains `format: "sonic-heroes-collision-tree-query-v1"`, `passed`,
`input_name`, `input_bytes`, `node_count`, `raw_root_length`,
`effective_root_length`, `query_count`, `error` and `results`. On a valid tree,
the byte/count fields describe the decoded serialized header. On initialization
failure they are zero/default values and are not source-file inspection results.
Each result contains `id`, `point`, `ok`, `error`, `node` and `center`.
The complete value-copy node has `number`, `parent`, `first_child`, `neighbors`,
`reference_count`, `raw_reference_word`, `grid_x`, `grid_z`, `depth`, `reserved`
and decoded `references`. A failed lookup has null node/center fields.

Exit zero means the entire batch succeeded. A resource or lookup failure returns
one and writes a failed report; early manifest/output/command errors return two
and need not write a report. Callers must check the current exit status before
accepting any existing report. No partial batch may declare `passed: true`.

Reports require a `.json` extension and distinct identities from both inputs.
Canonical case-insensitive Windows paths, existing hardlink identities, output
reparse points and path ancestors are checked before writing and again before
replacement. Reports use a newly created temporary file in the destination
directory, flush/close it and atomically replace the chosen report. This follows
the established segment CLI behavior without changing that tool's interface.

## Generated coverage and exact comparisons

The default generator includes root split values and their immediately adjacent
float32 values, distinct leaf interiors, at least one leaf at every available
depth, every available reference-storage class (zero, one, two, or external),
selected deeper split neighborhoods, eight outside-root directions, and Y-only
variations. Original-data positions are generated in memory and serialized only
to ignored local manifests.

`--all-leaves` adds one representable finite interior point for every serialized
leaf. The independent partition construction makes its expected leaf unique,
avoiding a quadratic scan of all regions for all leaf interiors. If any serialized
leaf has no finite float32 interior, the coverage gate fails explicitly; such
leaves are not silently omitted. Original resources are never repaired.

Every CLI invocation remains limited to 256 queries. The full run splits the
generated points into separate bounded manifests and reports; it does not raise
the production query budget. Every query checks exact selected node identity,
all scalar/list metadata and decoded reference IDs, exact float32 point/center
values (semantic signed-zero equality permitted), and copied Y. Integers and
booleans are distinguished. No geometric epsilon or nearest-surface policy is
involved in this point-to-leaf comparison.

Authored oracle self-checks cover masked length, all four quadrant selections,
equality and adjacent float values, outside-root routing, Y preservation,
manifest round-tripping and rejection of modified centers, references, node
field types and pass status. The authored PowerShell CLI fixture covers ordinary
quadrants, ties, outside selection, all reference-storage classes, malformed
batches, query limits, invalid UTF-8, real hardlink/case aliases, unchanged
inputs, and replacement of a previous successful report with a resource failure.

## Running the comparison

```powershell
scripts/invoke-python.ps1 -ScriptPath tests/reference_collision_tree_oracle.py -ScriptArguments @('--self-test')
scripts/invoke-python.ps1 -ScriptPath tests/reference_collision_tree_oracle.py -ScriptArguments @('--project-root',[string]$PWD,'--cli',(Join-Path $PWD 'build/managed-win32/Release/HeroesCollisionTreeQuery.exe'),'--output-dir',(Join-Path $PWD 'build/collision-tree-validation'),'--all-leaves')
```

Use the Debug executable and a separate output directory to check that
configuration. Default inputs are all three Seaside collision resources;
`--input` may be repeated for up to eight distinct case-insensitive stems.
`--generation-only` reads and generates in memory without writing or executing
the CLI; its output is explicitly labelled as generation rather than agreement.

Output must be beneath the selected project's ignored `build/`. Per-batch
manifests and reports include original geometry-derived values and remain local.
Aggregate summaries record source/executable/oracle/manifest/report hashes,
coverage, counts and discrepancy messages without original node/reference arrays
or point/center vectors. Linked/reparse output paths and input/executable aliases
are refused; oracle-authored files are replaced atomically. Before the first
directory or file mutation, every planned manifest, CLI report, error log and
aggregate output is checked against every input, executable and supporting
source path. The same identity guard runs again for each write. Canonical paths
are explicitly folded for Windows case equality, including missing final-name
spellings, and existing file identities and link counts are checked.

`tests/collision_tree_oracle_output_safety.ps1` retains an authored end-to-end
regression using a synthetic `.cl` fixture, with no original game data. It places
valid input bytes at the chosen aggregate, per-input aggregate and case-only
aggregate paths, invokes the actual Python entry point, and requires rejection
for protected identity before any batch directory exists. Input hashes must
remain unchanged. This checks the main program's preflight wiring in addition
to its lower-level authored identity-guard fixtures.

After the ordinary build has created the authored fixture, run the retained
regression with an explicit Python executable:

```powershell
tests/collision_tree_oracle_output_safety.ps1 -PythonPath local/tools/python-3.15.2/python.exe -OraclePath tests/reference_collision_tree_oracle.py -ProjectRoot ([string]$PWD) -QueryTool build/managed-win32/Release/HeroesCollisionTreeQuery.exe -Fixture build/managed-win32/synthetic-collision.cl
```

All ten end-to-end safety checks passed on 21 November 2026. This explicit
Python-dependent validation is separate from the 26 ordinary CTest groups.

## Recorded coverage

Read-only generation on 21 November 2026 passed the authored self-checks and
produced 35 queries for each auxiliary file and 182 for the main file, 252 total.
The main default covers 99 distinct leaves, every available leaf depth and all
four reference-storage classes. Both auxiliary files have four leaves, all using
external reference lists, and every one is selected.

The integrated Win32 Release build passes all 26 CTest groups, including 87
native tree checks and 37 batch CLI checks. The tree and CLI checks also pass
in Debug. Production Debug links retain the complete original translation unit
with explicit `/OPT:NOREF`; its retained symbols contain no test-hook names.

On the same date, actual `--all-leaves` comparisons passed in both Release and
Debug with zero discrepancies: 35 + 35 + 16,916 = 16,986 queries across 69 bounded
batches per configuration. Every one of the 16,777 main leaves and eight
auxiliary leaves is selected by its generated interior point. Every serialized
leaf has a finite float32 interior; all node metadata, decoded reference lists,
point/center float32 values and copied Y agree with the independent construction.
The main resource uses 67 separate CLI batches. Complete reports and executable
hashes are retained under the separate ignored validation output directories.

This evidence establishes the selected original functions' Windows host
execution against the independently derived regions and source records. It does
not establish console hardware numerics, full OCTREE collision traversal,
moving/surface response, original visibility, player integration or gameplay.
