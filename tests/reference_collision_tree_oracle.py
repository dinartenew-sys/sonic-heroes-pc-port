"""Independent half-open leaf-region comparison for original OCTREE X/Z lookup.

Only authored logic is embedded. Original resources, query manifests, complete
node/reference reports, and generated evidence remain in the project's build/.
"""
from __future__ import annotations

import argparse
from collections import Counter
import copy
import hashlib
import json
import math
import os
from pathlib import Path
import runpy
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
FORMAT = "sonic-heroes-collision-tree-query-v1"
UPSTREAM_COMMIT = "2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208"
SOURCE_SHA256 = "37b6dc5c298b0270f63a05e1efcb815d610f87fd7784035574af91585f6578fe"
NODE_FIELDS = ("number", "parent", "first_child", "neighbors", "reference_count",
               "raw_reference_word", "grid_x", "grid_z", "depth", "reserved", "references")
MAX_QUERIES, MAX_REPORT_BYTES = 256, 128 * 1024 * 1024


def digest(data):
    return hashlib.sha256(data).hexdigest()


def f32(value):
    value = struct.unpack(">f", struct.pack(">f", value))[0]
    if not math.isfinite(value):
        raise ValueError("Nonfinite or overflowing float32 intermediate")
    return value


def bits(value):
    return struct.unpack(">I", struct.pack(">f", value))[0]


def same_float(first, second):
    if type(second) not in (int, float) or not math.isfinite(second):
        return False
    try:
        return first == second == 0 or bits(first) == bits(second)
    except (OverflowError, struct.error):
        return False


def same_integers(first, second):
    if isinstance(first, list):
        return isinstance(second, list) and len(first) == len(second) and all(
            same_integers(a, b) for a, b in zip(first, second))
    return type(second) is int and first == second


def neighbor(value, positive):
    """Adjacent finite binary32, including either sign of zero."""
    word = bits(value)
    if value == 0:
        return struct.unpack(">f", struct.pack(">I", 1 if positive else 0x80000001))[0]
    word += 1 if (value > 0) == positive else -1
    result = struct.unpack(">f", struct.pack(">I", word))[0]
    if not math.isfinite(result):
        raise ValueError("No finite adjacent float32")
    return result


def derive(resource):
    """Derive each leaf's half-open ancestor region, independently of point descent."""
    header, nodes = resource["header"], resource["nodes"]
    length = struct.unpack(">f", struct.pack(">I", bits(header["root_length"]) & ~0xFFF))[0]
    if not math.isfinite(length) or length <= 0 or not 0 <= header["max_depth"] <= 15:
        raise ValueError("Masked root length/depth cannot initialize the original tree")
    half = [f32(length * 0.5)]
    for _ in range(header["max_depth"]):
        half.append(f32(half[-1] * 0.5))
    minimum = (f32(header["root_center"][0] - half[0]),
               f32(header["root_center"][2] - half[0]))
    scale = f32(length * f32(1.0 / (1 << header["max_depth"])))
    centers = []
    for node in nodes:
        if not 0 <= node["depth"] <= header["max_depth"]:
            raise ValueError("Node depth exceeds initialized original depth array")
        centers.append(tuple(f32(minimum[axis] + f32(half[node["depth"]] +
                             f32(f32(node[key]) * scale)))
                             for axis, key in enumerate(("grid_x", "grid_z"))))
    bounds = {}
    pending = [(0, (-math.inf, math.inf, -math.inf, math.inf))]
    leaves = []
    while pending:
        index, region = pending.pop()
        if index in bounds:
            raise ValueError("Repeated/cyclic node in independent region construction")
        bounds[index] = region
        node = nodes[index]
        if not node["first_child"]:
            leaves.append((index, region))
            continue
        x, z = centers[index]
        x0, x1, z0, z1 = region
        for quadrant in range(4):
            child = node["first_child"] + quadrant
            if not 0 <= child < len(nodes):
                raise ValueError("Child index outside complete node table")
            child_region = (max(x0, x) if quadrant & 1 else x0,
                            x1 if quadrant & 1 else min(x1, x),
                            max(z0, z) if quadrant & 2 else z0,
                            z1 if quadrant & 2 else min(z1, z))
            pending.append((child, child_region))
    if len(bounds) != len(nodes):
        raise ValueError("Unreachable node in independent region construction")
    return {"length": length, "minimum": minimum, "scale": scale,
            "centers": centers, "bounds": bounds, "leaves": sorted(leaves)}


def classify(point, resource, derived):
    """Select the unique leaf rectangle containing X/Z; Y is deliberately irrelevant."""
    x, y, z = point
    matches = [index for index, (x0, x1, z0, z1) in derived["leaves"]
               if x0 <= x < x1 and z0 <= z < z1]
    if len(matches) != 1:
        raise ValueError("Independent half-open regions do not partition this point uniquely")
    index = matches[0]
    cx, cz = derived["centers"][index]
    return {"node": resource["nodes"][index], "center": [cx, y, cz]}


def interior(lower, upper, fallback, length):
    if lower >= upper:
        return None
    if math.isinf(lower) and math.isinf(upper):
        candidate = fallback
    elif math.isinf(lower):
        candidate = f32(upper - length)
    elif math.isinf(upper):
        candidate = f32(lower + length)
    else:
        candidate = f32(lower + (upper - lower) * 0.5)
    if candidate < lower:
        candidate = lower
    if candidate >= upper:
        candidate = neighbor(upper, False)
    return candidate if lower <= candidate < upper else None


def generate(resource, all_leaves=False):
    derived = derive(resource)
    queries = []

    def add(label, point, category, known_leaf=None):
        point = tuple(f32(value) for value in point)
        if known_leaf is None:
            expected = classify(point, resource, derived)
        else:
            # Construction partitions each parent region into disjoint half-open
            # children. A point inside a derived leaf region therefore has that
            # unique expected index without an O(leaves^2) all-region rescan.
            x0, x1, z0, z1 = derived["bounds"][known_leaf]
            if not x0 <= point[0] < x1 or not z0 <= point[2] < z1:
                raise ValueError("Generated leaf-interior point does not satisfy its region")
            cx, cz = derived["centers"][known_leaf]
            expected = {"node": resource["nodes"][known_leaf], "center": [cx, point[1], cz]}
        queries.append({"id": label, "point": point, "category": category, "expected": expected})

    # Root equality and adjacent binary32 values expose the >= quadrant tie rule.
    cx, cz = derived["centers"][0]
    for ix, x in enumerate((neighbor(cx, False), cx, neighbor(cx, True))):
        for iz, z in enumerate((neighbor(cz, False), cz, neighbor(cz, True))):
            add(f"root-boundary-{ix}-{iz}", (x, 0, z), "root_boundary")

    # Sample distinct reachable leaf interiors, including reference-storage classes.
    feasible = []
    for index, (x0, x1, z0, z1) in derived["leaves"]:
        x = interior(x0, x1, cx, derived["length"])
        z = interior(z0, z1, cz, derived["length"])
        if x is not None and z is not None:
            feasible.append((index, x, z))
    if not feasible:
        raise ValueError("No representable finite leaf interiors")
    if len(feasible) != len(derived["leaves"]):
        raise ValueError("Some serialized leaf regions have no finite float32 interior; coverage cannot pass")
    selected = {round(i * (len(feasible) - 1) / 31) for i in range(32)}
    categories = {}
    for slot, (index, _, _) in enumerate(feasible):
        count = resource["nodes"][index]["reference_count"]
        categories.setdefault(("references", min(count, 3)), slot)
        categories.setdefault(("depth", resource["nodes"][index]["depth"]), slot)
    selected.update(categories.values())
    if all_leaves:
        selected = range(len(feasible))
    for slot in sorted(selected):
        index, x, z = feasible[slot]
        add(f"leaf-interior-{index}", (x, 7.25, z), "leaf_interior", known_leaf=index)

    # Internal equality cases at several depths. Ancestor constraints remain part
    # of classification, so inconsistent serialized grid values are not repaired.
    branches = [index for index, node in enumerate(resource["nodes"]) if node["first_child"]]
    selected_branches = {0}
    if branches:
        selected_branches.update(branches[round(i * (len(branches) - 1) / 11)] for i in range(12))
        deepest = max(branches, key=lambda index: resource["nodes"][index]["depth"])
        selected_branches.add(deepest)
    for index in sorted(selected_branches):
        if not resource["nodes"][index]["first_child"]:
            continue
        x, z = derived["centers"][index]
        for ix, px in enumerate((neighbor(x, False), x, neighbor(x, True))):
            for iz, pz in enumerate((neighbor(z, False), z, neighbor(z, True))):
                add(f"branch-boundary-{index}-{ix}-{iz}", (px, -3.5, pz), "branch_boundary")

    # The original lookup deliberately has no root-square rejection.
    length = derived["length"]
    xmin, zmin = derived["minimum"]
    for ix, x in enumerate((f32(xmin - length), cx, f32(xmin + 2 * length))):
        for iz, z in enumerate((f32(zmin - length), cz, f32(zmin + 2 * length))):
            if ix != 1 or iz != 1:
                add(f"outside-root-{ix}-{iz}", (x, 1, z), "outside_root")
    for index, y in enumerate((-1.0e20, -1.0, -0.0, 1.0, 1.0e20)):
        add(f"y-ignored-{index}", (cx, y, cz), "y_ignored")
    if not all_leaves and len(queries) > MAX_QUERIES:
        raise ValueError("Authored generation exceeds manifest query budget")
    distinct = {query["expected"]["node"]["number"] for query in queries}
    if len(distinct) < min(12, len(feasible)):
        raise ValueError("Distinct actual leaf coverage below generation gate")
    return queries, {"query_count": len(queries), "distinct_leaf_count": len(distinct),
                     "feasible_leaf_count": len(feasible), "serialized_leaf_count": len(derived["leaves"]),
                     "categories": dict(Counter(query["category"] for query in queries)),
                     "selected_leaf_depths": sorted({query["expected"]["node"]["depth"] for query in queries}),
                     "selected_reference_classes": sorted({min(query["expected"]["node"]["reference_count"], 3)
                                                            for query in queries}),
                     "all_leaves": all_leaves, "raw_root_length": resource["header"]["root_length"],
                     "effective_root_length": derived["length"]}


def manifest(queries):
    if not 1 <= len(queries) <= MAX_QUERIES:
        raise ValueError("Each CLI batch requires 1..256 point queries")
    lines = ["heroes_collision_tree_queries 1"]
    for query in queries:
        lines.append("point " + json.dumps(query["id"], ensure_ascii=False) + " " +
                     " ".join(format(value, ".9g") for value in query["point"]))
    payload = ("\n".join(lines) + "\n").encode("utf-8")
    if len(payload) > 1024 * 1024:
        raise ValueError("Generated manifest exceeds declared byte budget")
    return payload


def compare(resource, queries, report):
    errors = []
    if report.get("format") != FORMAT or report.get("passed") is not True or report.get("error") != "":
        errors.append("Batch format, pass status or error differs")
    header = resource["header"]
    for key, expected in (("input_bytes", header["file_size"]), ("node_count", header["node_count"]),
                          ("query_count", len(queries))):
        if type(report.get(key)) is not int or report[key] != expected:
            errors.append(f"Root {key} differs")
    if not same_float(header["root_length"], report.get("raw_root_length")) or not same_float(
            derive(resource)["length"], report.get("effective_root_length")):
        errors.append("Raw or masked root length differs")
    rows = report.get("results")
    if not isinstance(rows, list) or len(rows) != len(queries):
        return errors + ["Complete result count differs"]
    for query, actual in zip(queries, rows):
        label = query["id"]
        expected = query["expected"]
        if not isinstance(actual, dict) or actual.get("id") != label or actual.get("ok") is not True or actual.get("error") != "":
            errors.append(f"{label}: result identity or success differs")
            continue
        point = actual.get("point")
        center = actual.get("center")
        if not isinstance(point, list) or len(point) != 3 or any(not same_float(a, b) for a, b in zip(query["point"], point)):
            errors.append(f"{label}: point float32 differs")
        if not isinstance(center, list) or len(center) != 3 or any(not same_float(a, b) for a, b in zip(expected["center"], center)):
            errors.append(f"{label}: center float32 differs")
        node = actual.get("node")
        if not isinstance(node, dict) or any(not same_integers(expected["node"][key], node.get(key)) for key in NODE_FIELDS):
            errors.append(f"{label}: node metadata or decoded reference list differs")
    return errors


def output_scope(project, output):
    project, output = project.resolve(), output.absolute()
    build = project / "build"
    if output.resolve().is_relative_to(build.resolve()) is False or output.resolve() == build.resolve():
        raise ValueError("Generated evidence must be beneath the selected ignored project build/")
    for parent in (build, *output.parents, output):
        if parent.exists() and (parent.is_symlink() or (hasattr(parent, "is_junction") and parent.is_junction())):
            raise ValueError("Generated output may not traverse symlinks or junctions")
    return output


def identity_key(path):
    # Canonicalize existing ancestors and explicitly fold case even when the
    # final Windows spelling does not exist yet or a directory is case-sensitive.
    return os.path.normcase(str(path.resolve())).casefold()


def guard_output(project, path, protected):
    output_scope(project, path.parent)
    if path.is_symlink() or (hasattr(path, "is_junction") and path.is_junction()):
        raise ValueError("Generated output must not replace a symbolic link or junction")
    exists = path.exists()
    if exists and (not path.is_file() or path.stat().st_nlink != 1):
        raise ValueError("Generated output must not replace a linked or nonregular file")
    key = identity_key(path)
    for original in protected:
        if key == identity_key(original) or (exists and original.exists() and os.path.samefile(path, original)):
            raise ValueError("Generated evidence aliases a protected input, executable, or source")


def preflight_outputs(project, paths, protected):
    identities = set()
    for path in paths:
        key = identity_key(path)
        if key in identities:
            raise ValueError("Generated output paths collide under Windows case-insensitive identity")
        identities.add(key)
        guard_output(project, path, protected)


def write_atomic(path, payload, guard):
    guard(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    guard(path)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, prefix=path.name + ".tmp-", delete=False) as stream:
            temporary = Path(stream.name)
            stream.write(payload)
            stream.flush()
            os.fsync(stream.fileno())
        guard(path)
        os.replace(temporary, path)
        temporary = None
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def self_test():
    nodes = []
    for index, (x, z) in enumerate(((0, 0), (0, 0), (4, 0), (0, 4), (4, 4))):
        nodes.append({"number": index, "parent": 0, "first_child": 1 if index == 0 else 0,
                      "neighbors": [0, 0, 0, 0], "reference_count": index - 1 if index else 0,
                      "raw_reference_word": 0, "grid_x": x, "grid_z": z,
                      "depth": 0 if index == 0 else 1, "reserved": [0] * 7,
                      "references": list(range(index - 1)) if index else []})
    resource = {"header": {"root_center": [0, 17, 0], "root_length": 8.000001,
                            "max_depth": 3, "file_size": 123, "node_count": 5}, "nodes": nodes}
    derived = derive(resource)
    assert derived["length"] == 8 and derived["centers"][0] == (0, 0)
    for point, expected in (((-1, 8, -1), 1), ((0, 2, -1), 2), ((-1, 7, 0), 3), ((0, 13, 0), 4),
                            ((-1e8, 0, 1e8), 3), ((neighbor(0, False), 0, neighbor(0, False)), 1)):
        result = classify(point, resource, derived)
        assert result["node"]["number"] == expected and result["center"][1] == point[1]
    queries, coverage = generate(resource)
    assert coverage["distinct_leaf_count"] == 4 and len(queries) <= 256
    assert manifest(queries).startswith(b'heroes_collision_tree_queries 1\npoint "')
    report = {"format": FORMAT, "passed": True, "error": "", "input_bytes": 123,
              "node_count": 5, "raw_root_length": resource["header"]["root_length"],
              "effective_root_length": 8, "query_count": len(queries), "results": []}
    for query in queries:
        report["results"].append({"id": query["id"], "point": list(query["point"]), "ok": True,
                                  "error": "", **copy.deepcopy(query["expected"])})
    assert not compare(resource, queries, report)
    for mutate in (lambda row: row["center"].__setitem__(0, 1),
                   lambda row: row["node"]["references"].append(65535),
                   lambda row: row["node"].__setitem__("first_child", False),
                   lambda row: row.__setitem__("ok", False)):
        damaged = copy.deepcopy(report)
        mutate(damaged["results"][0])
        assert compare(resource, queries, damaged)
    # All planned outputs are checked before the first mutation, including
    # aggregate/error files and aliases whose final case spelling is missing.
    with tempfile.TemporaryDirectory(prefix="heroes-tree-oracle-authored-") as temporary:
        project = Path(temporary)
        folder = project / "build/evidence"
        folder.mkdir(parents=True)
        protected = folder / "summary.json"
        protected.write_bytes(b"authored-input")
        safe_output = folder / "not-created/output.json"
        for alias in (protected, protected.with_name("SUMMARY.JSON")):
            try:
                preflight_outputs(project, (safe_output, alias), (protected,))
            except ValueError:
                pass
            else:
                raise AssertionError("Protected aggregate/case alias was accepted")
            assert not safe_output.parent.exists() and protected.read_bytes() == b"authored-input"
        for name in ("custom/oracle.json", "custom/batch-000/cli-error.log"):
            original = folder / name
            original.parent.mkdir(parents=True, exist_ok=True)
            original.write_bytes(b"authored-protected")
            try:
                preflight_outputs(project, (safe_output, original), (original,))
            except ValueError:
                pass
            else:
                raise AssertionError("Protected per-input/error output was accepted")
            assert original.read_bytes() == b"authored-protected" and not safe_output.parent.exists()
    print("Collision tree oracle self-test: mask, half-open ties, outside-root routing, Y preservation, exact metadata/reference and mutation checks passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-root", type=Path, default=ROOT)
    parser.add_argument("--cli", type=Path)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--input", type=Path, action="append")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--generation-only", action="store_true", help="Read-only in-memory coverage; no execution claim")
    parser.add_argument("--all-leaves", action="store_true", help="One finite interior point for every serialized leaf, in bounded CLI batches")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    project = args.project_root.resolve()
    source_path = project / "upstream/src/game/octree.cpp"
    parser_path = project / "tests/reference_collision_oracle.py"
    source = source_path.read_bytes().replace(b"\r\n", b"\n")
    if digest(source) != SOURCE_SHA256:
        raise ValueError("Pinned original octree.cpp source hash differs")
    reference_parser = runpy.run_path(str(parser_path))["parse_reference"]
    inputs = args.input or [project / "orig/G9SE8P/disc/files/collisions" / name
                           for name in ("s01_wt.cl", "s01_xx.cl", "s01.cl")]
    inputs = [path.resolve() for path in inputs]
    if not 1 <= len(inputs) <= 8 or len({path.stem.casefold() for path in inputs}) != len(inputs):
        raise ValueError("Require 1..8 inputs with distinct case-insensitive stems")
    if not args.generation_only and (args.cli is None or args.output_dir is None):
        raise ValueError("Execution requires --cli and --output-dir; generation-only writes nothing")
    output = output_scope(project, args.output_dir) if not args.generation_only else None
    cli = args.cli.resolve() if args.cli else None
    if not args.generation_only and not cli.is_file():
        raise ValueError("The selected tree lookup executable must exist")
    protected = (*inputs, Path(__file__).resolve(), parser_path.resolve(), source_path.resolve())
    if cli is not None:
        protected += (cli,)
    plans, planned_outputs = [], []
    if output is not None:
        planned_outputs.append(output / "summary.json")
    # Parse/generate every input and enumerate every possible write before the
    # first mkdir, report, manifest, aggregate, or diagnostic-log mutation.
    for path in inputs:
        raw = path.read_bytes()
        resource = reference_parser(raw)
        queries, coverage = generate(resource, all_leaves=args.all_leaves)
        batches = [queries[begin:begin + MAX_QUERIES] for begin in range(0, len(queries), MAX_QUERIES)]
        payloads = [manifest(batch) for batch in batches]
        summary = {"input_name": path.name, "input_sha256": digest(raw), "input_bytes": len(raw),
                   "node_count": len(resource["nodes"]), "batch_count": len(batches),
                   "manifest_sha256": [digest(payload) for payload in payloads],
                   **coverage, "executed": False, "passed": False, "errors": []}
        plans.append((path, resource, queries, batches, payloads, summary))
        if output is not None:
            planned_outputs.append(output / path.stem / "oracle.json")
            for batch_index in range(len(batches)):
                folder = output / path.stem / f"batch-{batch_index:03}"
                planned_outputs.extend(folder / name for name in ("queries.queries", "results.json", "cli-error.log"))
    if output is not None:
        preflight_outputs(project, planned_outputs, protected)
    guard = lambda path: guard_output(project, path, protected)
    summaries = []
    for path, resource, queries, batches, payloads, summary in plans:
        if not args.generation_only:
            errors, hashes = [], []
            for batch_index, (batch, payload) in enumerate(zip(batches, payloads)):
                folder = output_scope(project, output / path.stem / f"batch-{batch_index:03}")
                manifest_path, report_path = folder / "queries.queries", folder / "results.json"
                write_atomic(manifest_path, payload, guard)
                guard(report_path)
                result = subprocess.run([str(cli), "--input", str(path), "--queries", str(manifest_path),
                                         "--report", str(report_path)], capture_output=True, timeout=30, check=False)
                if result.returncode != 0:
                    write_atomic(folder / "cli-error.log", result.stdout + result.stderr, guard)
                    raise ValueError(f"Tree lookup CLI failed for {path.name}; current report cannot be accepted")
                if not report_path.is_file() or report_path.stat().st_size > MAX_REPORT_BYTES:
                    raise ValueError("Missing or oversized tree lookup CLI report")
                report_bytes = report_path.read_bytes()
                errors.extend(compare(resource, batch, json.loads(report_bytes)))
                hashes.append(digest(report_bytes))
            summary.update(executed=True, passed=not errors, errors=errors, cli_report_sha256=hashes)
            write_atomic(output_scope(project, output / path.stem) / "oracle.json", (json.dumps(summary, indent=2) + "\n").encode(), guard)
        summaries.append(summary)
        print(f"{path.name}: {len(queries)} point cases, {summary['distinct_leaf_count']} distinct leaves; " +
              (f"{len(summary['errors'])} discrepancies" if summary["executed"] else "generated only, not executed"))
    if output is not None:
        summary = {"schema_version": 1, "check": "Independent half-open regions versus original OCTREE point lookup",
                   "upstream_commit": UPSTREAM_COMMIT, "source_sha256": SOURCE_SHA256,
                   "oracle_sha256": digest(Path(__file__).read_bytes()), "cli_sha256": digest(cli.read_bytes()),
                   "passed": all(item["passed"] for item in summaries), "inputs": summaries}
        write_atomic(output / "summary.json", (json.dumps(summary, indent=2) + "\n").encode(), guard)
        if not summary["passed"]:
            raise SystemExit(1)


if __name__ == "__main__":
    main()
