# Independent analytic segment-query comparison

`HeroesCollisionQuery` runs a bounded text batch against one decoded `.cl`
resource. It calls `port::collision_query::Segment`, which tests every stored
polygon through the checked reconstructed original segment/triangle primitive
and selects the nearest contact-derived fraction. The Python script
`tests/reference_collision_query_oracle.py` computes expected intersections
independently with binary64 plane intersection and dot-product barycentrics.

This comparison joins independent serialization evidence to actual execution
of the reconstructed original primitive and an authored exhaustive host
selection policy. It does not execute original OCTREE traversal, original
surface predicates, response code or gameplay. It does not establish GameCube
floating-point or retail numerical parity.

## Source and host query contract

The upstream pin is `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. The selected original source is
[`src/game/calc_colli.cpp`](https://github.com/Jovinull/sonicheroes/blob/2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208/src/game/calc_colli.cpp),
Git blob `b5b78dc1498d01356ae350402241437e2ee2f94d`, normalized SHA-256
`5a589e2d90900d50dcd4935dea251528016f93812a0200306e90ff1f5595028e`.
Its `clIntersectTriangle` uses one-sided determinant rejection at
`det < 0.0001`, with inclusive barycentric and segment boundaries.
`clDetectLS2T` emits source bits `1` for a hit and `0x80` for a miss and
computes each float contact component as `start + delta*t`.

The checked bridge and its supported compiler boundary are documented in
`docs/COLLISION_MATH.md`. The batch API uses full segment displacement, not an
endpoint or normalized direction. It validates complete geometry before the
first primitive call, works on local scratch, and does not mutate the decoded
resource. Raw attributes, groups, adjacency and node membership do not filter
this authored query policy. Every stored polygon participates, including
polygons absent from the serialized tree's reference union.

The host selects the smallest fraction recovered from the rounded contact
along the largest-magnitude displacement component. Exact ties retain the
lowest polygon index because the table is scanned in order. If that fraction
is slightly greater than one, it clamps only when the contact equals the
rounded float endpoint itself; the original contact is not changed. This is
an explicit host selection rule, not a recovered original selection policy.

## Bounded manifest and CLI

```text
heroes_collision_queries 1
# sx sy sz followed by displacement dx dy dz
segment "authored-example" 0.5 1 0.5 0 -2 0
```

The example is authored format documentation, not a query against any specific
original resource. Invoke the CLI with exactly one value for each option:

```powershell
build/managed-win32/Release/HeroesCollisionQuery.exe --input orig/G9SE8P/disc/files/collisions/s01_wt.cl --queries build/collision-query-validation/s01_wt/queries.queries --report build/collision-query-validation/s01_wt/results.json
```

The UTF-8 manifest may contain a UTF-8 BOM, empty lines and `#` comments.
Its first noncomment record must be exactly `heroes_collision_queries 1`.
Each remaining record requires `segment`, a quoted unique identifier and
exactly six separate numeric tokens. Quoted strings use standard quoted-string
escaping. Identifiers contain 1..128 UTF-8 bytes without ASCII control
characters. The file is bounded to 1 MiB and 1..256 queries. Numbers use the
classic decimal locale, must parse as complete finite float32 tokens, and
must remain within the bridge's authored magnitude bound of `1e10`.
Unknown options, repeated options, malformed records and trailing syntax fail.

The resource is decoded once with `collision::ReadFile`; empty geometry is a
CLI error even though the lower-level query API can represent an empty miss.
An invalid resource or any failed query makes the entire batch fail. A failed
batch cannot declare a successful partial result. Exit code zero means the
whole batch completed, one means resource/query rejection, and two means a
manifest, command-line or output error. On an early syntax/output error, no new
report is required; callers must check the current exit code before reading an
older report.

Reports require a `.json` extension and distinct identities from both inputs.
Alias checks include case-insensitive canonical Windows path comparison and
existing-file identity. Existing linked/reparse output files and output paths
through junctions or symlinks are rejected. A newly created temporary file in
the destination directory is written, flushed and closed before an atomic
replacement. Identity checks are repeated before replacement. The CLI itself
accepts explicitly chosen report directories; the independent oracle below
restricts every generated output to the project's ignored `build/`.

## JSON report contract

The root contains `format: "sonic-heroes-collision-query-v1"`, `passed`,
`input_name`, `input_bytes`, `position_count`, `polygon_count`, `node_count`,
`query_count`, `error` and `results`. The source counts describe the decoded
resource. Each result, in manifest order, contains:

- `id`, `start` and `delta`.
- `ok`, `hit`, `source_bits`, `tested_polygons` and `error`.
- `polygon_index`, `contact`, `fraction`, `raw_attribute`, `group` and `normal`.

The last six fields are meaningful only for a successful hit and are JSON
`null` otherwise. `tested_polygons` must equal the complete polygon count on
every successful query, including a miss. Floating numbers use enough decimal
digits to preserve the source float32 components and the host double fraction.
Complete query reports contain original geometry-derived data and remain local.

## Independent expected intersections

The oracle reuses only the independently authored big-endian parser in
`tests/reference_collision_oracle.py`; it does not use the C++ resource dump,
query code or primitive to compute expectations. It reads each original `.cl`
in place. That parser's 16 MiB source budget is an explicit narrower gate than
the production reader's 64 MiB default. Source field identity and the complete
byte-preservation comparison are documented in `docs/COLLISION_REFERENCE.md`.

For triangle `a,b,c`, the independent algorithm computes `ab=b-a`, `ac=c-a`
and `n=ab cross ac` in Python binary64. The source determinant convention is
equivalently `-dot(delta,n) >= 1e-4`. For the accepted side, plane intersection
is `t=dot(a-start,n)/dot(delta,n)` and `p=start+t*delta`. Barycentric coordinates
come from dot products of `ab`, `ac` and `p-a` and their 2x2 Gram determinant.
All coordinates must be nonnegative and `t` must lie in `[0,1]`.
This arithmetic is structurally different from the source's float32
cross/dot Moller-Trumbore sequence. An exact segment/triangle AABB necessary
test avoids unnecessary plane calculations; it does not choose the nearest
polygon or omit analytically possible contacts.

Every generated start and displacement component is quantized to float32
*before* independent intersection. The manifest uses nine significant decimal
digits, which round-trip those float32 values. The CLI's returned starts and
displacements must match those values bit-exactly except the semantic sign of
zero. Expected metadata comes directly from the independent source parser.

## Case generation and ambiguity gate

The deterministic generator visits a bounded permutation of at most 128
polygon candidates per input. It aims for 16 hit cases against 16 distinct
nearest polygon indices, with a required minimum of 12. A candidate segment
crosses a stored triangle's centroid along the geometric normal from its
stored winding; the half-length is bounded to 4..64 units using edge length.
The stored normal remains a separately checked raw metadata field.

The oracle tests the quantized segment against the complete polygon table.
An accepted nearest hit requires barycentric interior margin at least `0.10`,
fraction in `[0.1,0.9]`, no earlier uncertain boundary, and separation from the
second hit greater than both `1e-5` and eight times the declared fraction
tolerance. Tied or closely spaced surfaces, edge/end contacts, questionable
determinants and repeated nearest polygons are skipped and counted, never
labelled verified. There is no port-result-driven regeneration or acceptance.

Determinant uncertainty is checked on both sides of the `1e-4` source cutoff.
An AABB-overlapping triangle with binary64 determinant in `[1e-4/16,1e-4)`
is recorded as an unknown potentially earlier boundary before the analytic
miss return. Above the cutoff, a potentially intersecting triangle below
`16*1e-4` is also uncertain. This conservative band prevents float32 rounding
across the cutoff from being labelled a clear miss or used to certify a later
nearest hit. An authored counterexample exercises that rejection; it is skipped
as ambiguous rather than counted as a verified original-data hit or miss.

Six clear misses are required. The generator first tries reversed accepted
segments, retaining only independent analytic misses. Remaining misses use
short or zero displacements wholly outside the independently computed resource
bounds. An unsuccessful coverage gate fails the final summary even if every
available query agrees.

For a resource named `s01.cl`, a second mandatory gate visits at most 256
upward-facing candidates and casts full-height vertical segments. Four accepted
cases must each have at least two analytic hits, distinct nearest polygon IDs
and the same interior/separation requirements. Failure to find four fails the
summary. This checks actual competition between surfaces in the main resource,
in addition to the short normal-crossing cases. The current default batch has
22 queries each for `s01_wt.cl` and `s01_xx.cl`, plus 26 for `s01.cl`: 70 total.
Attempt, input and manifest budgets bound all generation.

## Numerical comparison

Hit/miss decisions, nearest polygon IDs, source bits, complete test counts,
raw attribute words, groups and stored normal bits must agree. There is no
numeric tolerance for these discrete or stored-value checks. Contact agreement
uses a per-axis absolute tolerance:

`max(1e-3, 8 * max(float32_ulp(start), float32_ulp(start+delta), float32_ulp(delta), float32_ulp(expected_contact)))`.

The small absolute floor covers ordinary float cross/dot/divide and final
contact rounding at stage scales. ULP scaling covers the explicitly quantized
binary32 coordinate grid at larger magnitudes; it is not a percentage of world
coordinates. Interior and nearest-separation gates avoid unstable edge and
surface-order conclusions. The tolerance is fixed in authored code before
actual CLI comparison, and reports expose its range and measured maximum
errors. A real disagreement must be investigated, not hidden by widening it.

The analytic fraction tolerance is the dominant-axis contact tolerance divided
by the absolute dominant displacement, plus `2e-12` for binary64 recovery.
Separately, the reported fraction must reproduce the *actual returned contact's*
dominant-axis fraction within four binary64 ULPs or `1e-15`, including the
documented exact-endpoint clamp. This separates source contact quantization
from the host's fraction-selection policy.

## Running the independent comparison

After building the CLI:

```powershell
scripts/invoke-python.ps1 -ScriptPath tests/reference_collision_query_oracle.py -ScriptArguments @('--cli','build/managed-win32/Release/HeroesCollisionQuery.exe','--output-dir','build/collision-query-validation')
```

The default inputs are `s01_wt.cl`, `s01_xx.cl` and `s01.cl` beneath
`orig/G9SE8P/disc/files/collisions/`. `--input` may be repeated for up to eight
inputs; case-insensitive filename stems must be distinct. `--project-root`
selects the integrated project explicitly when running a staged script.
`--self-test` executes authored analytic fixtures without any original file.
The standard-library-only script works with the installed embedded Python.

For each input, the oracle writes `queries.queries`, the complete CLI
`results.json` and an aggregate `oracle.json` under `<output-dir>/<stem>/`.
`summary.json` contains source/manifest/executable/report hashes, source counts,
coverage, skip reasons, fixed tolerances, maximum discrepancies and overall
status. It contains no original vertex/polygon arrays or contact vectors.
Nonzero CLI exits cannot be mistaken for a stale successful report.
Reports, query manifests and error logs remain ignored local data. Path scope,
case/identity aliases, symlinks, junctions and existing hardlinks are checked
before writes, with atomic replacement for oracle-authored files.

## Observed validation and limits

Authored self-checks passed for plane/contact calculation, winding reversal,
parallel/zero/outside/beyond-segment misses, inclusive edge/end contacts,
ambiguity rejection on both sides of the determinant cutoff, nearest ordering
and ties, raw metadata/contact mutations, and float32 manifest round-tripping.
The cutoff counterexample is deliberately quarantined, not promoted to a clear
miss. No original data is embedded in these fixtures.

Actual Release and Debug CLI comparisons rerun on 21 November 2026 both pass
all 70 cases with zero discrepancies:

| Resource | Normal-crossing hits | Clear misses | Competing-hit rays | Total |
| --- | --- | --- | --- | --- |
| `s01_wt.cl` | 16 | 6 | 0 | 22 |
| `s01_xx.cl` | 16 | 6 | 0 | 22 |
| `s01.cl` | 16 | 6 | 4 | 26 |

Each resource's 16 normal-crossing hits select distinct nearest polygon IDs;
each used 16 candidate attempts without skips. The four main-resource
competing cases select four distinct nearest polygons, with two analytic hits
per ray. They required 31 candidate attempts: 26 had fewer than two hits and
one failed the interior gate. The minimum accepted competing fraction gap is
`0.004411178560961293`. Contact tolerances range from `0.001` to `0.03125`,
unchanged by the cutoff-gate correction. The local Release and Debug summaries
under `build/collision-query-validation/` and
`build/collision-query-validation-debug/` record executable, script, manifest
and report hashes and remain authoritative for each execution.

The integrated Win32 Release build also passes all 24 CTest groups, including
1,504 primitive checks, 511 host-policy checks and 24 CLI checks. These authored
checks cover boundary, tie, malformed-input and output-protection behavior
separately from the selected unambiguous original-data cases.

Neither a comparison pass nor an exact serialization pass establishes original
tree traversal, surface response, moving collision, player integration,
one-sided policy selection in all callers, GameCube hardware numerics or a
playable port. Edge, endpoint, near-threshold and tied-surface behavior remains
covered by separately labelled authored primitive/host-policy fixtures, not by
the selected unambiguous original-data cases.
