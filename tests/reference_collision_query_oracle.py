"""Independent analytic .cl segment-query comparison against a host batch CLI.

Expected intersections use binary64 plane intersection and dot-product
barycentrics, rather than the source's binary32 Moller-Trumbore arithmetic.
Actual-data manifests and complete contact reports are written only beneath
the selected project's ignored build/. No original vectors are embedded here.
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
UPSTREAM_COMMIT = "2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208"
FORMAT = "sonic-heroes-collision-query-v1"
MAX_ATTEMPTS = 128
TARGET_HITS, MIN_HITS, TARGET_MISSES = 16, 12, 6
MAX_COMPETING_ATTEMPTS, REQUIRED_MAIN_COMPETING_HITS = 256, 4
CONTACT_ABSOLUTE_FLOOR = 1.0e-3
CONTACT_ULPS = 8
DETERMINANT_THRESHOLD = 1.0e-4
INTERIOR_MARGIN = 0.10
MAX_COMPONENT = 1.0e10


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def f32(value):
    return struct.unpack(">f", struct.pack(">f", value))[0]


def vector32(values):
    result = tuple(f32(value) for value in values)
    if len(result) != 3 or any(not math.isfinite(value) or abs(value) > MAX_COMPONENT for value in result):
        raise ValueError("Query component exceeds finite host float32 contract")
    return result


def ulp32(value):
    bits = struct.unpack(">I", struct.pack(">f", abs(value)))[0]
    exponent = (bits >> 23) & 255
    return math.ldexp(1.0, exponent - 150) if exponent else math.ldexp(1.0, -149)


def dot(first, second):
    return sum(a * b for a, b in zip(first, second))


def subtract(first, second):
    return tuple(a - b for a, b in zip(first, second))


def cross(first, second):
    return (first[1] * second[2] - first[2] * second[1],
            first[2] * second[0] - first[0] * second[2],
            first[0] * second[1] - first[1] * second[0])


def prepare_triangles(resource):
    triangles = []
    positions = resource["positions"]
    if not positions or not resource["polygons"]:
        raise ValueError("Actual-data query comparison requires nonempty geometry")
    if any(abs(value) > MAX_COMPONENT for position in positions for value in position):
        raise ValueError("Resource exceeds the checked original-math host component bound")
    for index, polygon in enumerate(resource["polygons"]):
        a, b, c = (tuple(positions[number]) for number in polygon["indices"])
        ab, ac = subtract(b, a), subtract(c, a)
        normal = cross(ab, ac)
        d00, d01, d11 = dot(ab, ab), dot(ab, ac), dot(ac, ac)
        denominator = d00 * d11 - d01 * d01
        triangles.append({"index": index, "vertices": (a, b, c), "a": a, "ab": ab, "ac": ac,
                          "normal": normal, "normal_squared": dot(normal, normal),
                          "d00": d00, "d01": d01, "d11": d11, "denominator": denominator,
                          "bounds_min": tuple(min(a[axis], b[axis], c[axis]) for axis in range(3)),
                          "bounds_max": tuple(max(a[axis], b[axis], c[axis]) for axis in range(3))})
    return triangles


def analyse(start, delta, triangles):
    """All triangles are considered; an exact AABB necessary test saves work."""
    endpoint = tuple(start[axis] + delta[axis] for axis in range(3))
    lower = tuple(min(start[axis], endpoint[axis]) for axis in range(3))
    upper = tuple(max(start[axis], endpoint[axis]) for axis in range(3))
    hits, near_boundary = [], []
    for triangle in triangles:
        if any(upper[axis] < triangle["bounds_min"][axis] or lower[axis] > triangle["bounds_max"][axis]
               for axis in range(3)):
            continue
        normal = triangle["normal"]
        plane_direction = dot(delta, normal)
        determinant = -plane_direction
        if determinant < DETERMINANT_THRESHOLD:
            # Binary32 cross/dot rounding can move a just-rejected binary64
            # determinant across the source cutoff. Quarantine the lower side
            # of the same factor-16 uncertainty band used below. Its analytic
            # intersection was not evaluated, so fraction zero conservatively
            # prevents either a clear miss or an unambiguous later hit.
            if determinant >= DETERMINANT_THRESHOLD / 16:
                near_boundary.append((0.0, "determinant_threshold"))
            continue
        if triangle["denominator"] <= 0 or triangle["normal_squared"] == 0:
            near_boundary.append((0.0, "ill_conditioned_triangle"))
            continue
        fraction = dot(subtract(triangle["a"], start), normal) / plane_direction
        if not -1.0e-5 <= fraction <= 1.0 + 1.0e-5:
            continue
        contact = tuple(start[axis] + delta[axis] * fraction for axis in range(3))
        ap = subtract(contact, triangle["a"])
        d20, d21 = dot(ap, triangle["ab"]), dot(ap, triangle["ac"])
        second = (triangle["d11"] * d20 - triangle["d01"] * d21) / triangle["denominator"]
        third = (triangle["d00"] * d21 - triangle["d01"] * d20) / triangle["denominator"]
        minimum = min(1.0 - second - third, second, third)
        if minimum >= -1.0e-5 and (minimum < 0.02 or fraction < 0.02 or fraction > 0.98):
            near_boundary.append((fraction, "triangle_or_segment_boundary"))
        if minimum >= -1.0e-5 and determinant < DETERMINANT_THRESHOLD * 16:
            near_boundary.append((fraction, "determinant_threshold"))
        if minimum >= 0 and 0 <= fraction <= 1:
            hits.append({"polygon_index": triangle["index"], "fraction": fraction,
                         "contact": contact, "interior_margin": minimum, "determinant": determinant})
    hits.sort(key=lambda hit: (hit["fraction"], hit["polygon_index"]))
    return hits, near_boundary


def contact_tolerances(start, delta, contact):
    return tuple(max(CONTACT_ABSOLUTE_FLOOR, CONTACT_ULPS * max(ulp32(start[axis]),
                     ulp32(start[axis] + delta[axis]), ulp32(delta[axis]), ulp32(contact[axis])))
                 for axis in range(3))


def qualify_hit(start, delta, hits, near_boundary):
    if not hits:
        return None, "no_analytic_hit"
    nearest = hits[0]
    if nearest["interior_margin"] < INTERIOR_MARGIN or not 0.1 <= nearest["fraction"] <= 0.9:
        return None, "nearest_not_interior"
    axis = max(range(3), key=lambda candidate: abs(delta[candidate]))
    if delta[axis] == 0:
        return None, "zero_displacement"
    tolerances = contact_tolerances(start, delta, nearest["contact"])
    fraction_tolerance = tolerances[axis] / abs(delta[axis]) + 2.0e-12
    separation = hits[1]["fraction"] - nearest["fraction"] if len(hits) > 1 else None
    if separation is not None and separation <= max(1.0e-5, 8 * fraction_tolerance):
        return None, "nearest_tie_or_insufficient_separation"
    if any(fraction <= nearest["fraction"] + 8 * fraction_tolerance for fraction, _ in near_boundary):
        return None, "earlier_uncertain_boundary"
    return {**nearest, "contact_tolerances": tolerances, "fraction_tolerance": fraction_tolerance,
            "nearest_fraction_gap": separation}, None


def generated_queries(resource, triangles):
    """Deterministic generation; no port output affects case acceptance."""
    accepted, skipped = [], Counter()
    polygon_count = len(triangles)
    stride = 7919
    while math.gcd(stride, polygon_count) != 1:
        stride += 1
    accepted_polygons = set()
    attempts = 0
    for attempt in range(min(MAX_ATTEMPTS, polygon_count)):
        attempts += 1
        triangle = triangles[(attempt * stride) % polygon_count]
        if triangle["normal_squared"] <= 0:
            skipped["degenerate_candidate"] += 1
            continue
        magnitude = math.sqrt(triangle["normal_squared"])
        unit = tuple(value / magnitude for value in triangle["normal"])
        centroid = tuple(sum(vertex[axis] for vertex in triangle["vertices"]) / 3 for axis in range(3))
        edges = [subtract(triangle["vertices"][1], triangle["vertices"][0]),
                 subtract(triangle["vertices"][2], triangle["vertices"][0]),
                 subtract(triangle["vertices"][2], triangle["vertices"][1])]
        half_length = max(4.0, min(64.0, min(math.sqrt(dot(edge, edge)) for edge in edges) * 0.125))
        start = vector32(centroid[axis] + unit[axis] * half_length for axis in range(3))
        delta = vector32(-unit[axis] * half_length * 2 for axis in range(3))
        hits, near_boundary = analyse(start, delta, triangles)
        expected, reason = qualify_hit(start, delta, hits, near_boundary)
        if expected is None:
            skipped[reason] += 1
            continue
        if expected["polygon_index"] in accepted_polygons:
            skipped["repeated_nearest_polygon"] += 1
            continue
        accepted_polygons.add(expected["polygon_index"])
        accepted.append({"id": f"hit-{len(accepted):03d}", "start": start, "delta": delta,
                         "expected": expected, "hit": True})
        if len(accepted) >= TARGET_HITS:
            break
    hit_count = len(accepted)
    # Reverse accepted normal-crossing segments, retaining only analytically
    # clear misses. Nearby back-facing surfaces are not assumed absent.
    misses = []
    for query in accepted:
        start = vector32(query["start"][axis] + query["delta"][axis] for axis in range(3))
        delta = vector32(-value for value in query["delta"])
        hits, near_boundary = analyse(start, delta, triangles)
        if not hits and not near_boundary:
            misses.append({"id": f"reverse-miss-{len(misses):03d}", "start": start, "delta": delta,
                           "hit": False, "expected": None})
        else:
            skipped["reverse_case_not_clear_miss"] += 1
        if len(misses) >= 3:
            break
    minimum = tuple(min(position[axis] for position in resource["positions"]) for axis in range(3))
    maximum = tuple(max(position[axis] for position in resource["positions"]) for axis in range(3))
    outside = (
        (tuple(maximum[axis] + 128 for axis in range(3)), (0, 0, 0)),
        (tuple(maximum[axis] + 128 for axis in range(3)), (0, -16, 0)),
        (tuple(minimum[axis] - 128 for axis in range(3)), (16, 0, 0)),
        (tuple(maximum[axis] + 256 for axis in range(3)), (-16, -16, -16)),
        (tuple(minimum[axis] - 256 for axis in range(3)), (0, 16, 0)),
        (tuple(maximum[axis] + 512 for axis in range(3)), (32, 0, 0)),
    )
    for candidate_start, candidate_delta in outside:
        if len(misses) >= TARGET_MISSES:
            break
        start, delta = vector32(candidate_start), vector32(candidate_delta)
        hits, near_boundary = analyse(start, delta, triangles)
        if hits or near_boundary:
            skipped["outside_case_not_clear_miss"] += 1
            continue
        misses.append({"id": f"outside-miss-{len(misses):03d}", "start": start, "delta": delta,
                       "hit": False, "expected": None})
    return accepted + misses, {"candidate_attempts": attempts, "accepted_hit_cases": hit_count,
                              "accepted_miss_cases": len(misses), "distinct_nearest_polygons": len(accepted_polygons),
                              "skipped_cases": dict(sorted(skipped.items()))}


def generated_competing_queries(resource, triangles):
    """Main-resource gate: full-height vertical rays with distinct contacts."""
    minimum_y = min(position[1] for position in resource["positions"])
    maximum_y = max(position[1] for position in resource["positions"])
    margin = max(128.0, (maximum_y - minimum_y) * 0.15)
    start_y = f32(maximum_y + margin)
    displacement_y = f32(minimum_y - margin - start_y)
    candidates = [triangle for triangle in triangles if triangle["normal_squared"] > 0 and
                  triangle["normal"][1] >= 0.10 * math.sqrt(triangle["normal_squared"])]
    stride = 7919
    while candidates and math.gcd(stride, len(candidates)) != 1:
        stride += 1
    accepted, skipped, nearest_polygons = [], Counter(), set()
    attempts = 0
    for attempt in range(min(MAX_COMPETING_ATTEMPTS, len(candidates))):
        attempts += 1
        triangle = candidates[(attempt * stride) % len(candidates)]
        centroid = tuple(sum(vertex[axis] for vertex in triangle["vertices"]) / 3 for axis in range(3))
        start = vector32((centroid[0], start_y, centroid[2]))
        delta = vector32((0, displacement_y, 0))
        hits, near_boundary = analyse(start, delta, triangles)
        if len(hits) < 2:
            skipped["fewer_than_two_analytic_hits"] += 1
            continue
        expected, reason = qualify_hit(start, delta, hits, near_boundary)
        if expected is None:
            skipped[reason] += 1
            continue
        if expected["polygon_index"] in nearest_polygons:
            skipped["repeated_nearest_polygon"] += 1
            continue
        nearest_polygons.add(expected["polygon_index"])
        expected["analytic_hit_count"] = len(hits)
        accepted.append({"id": f"competing-hit-{len(accepted):03d}", "start": start, "delta": delta,
                         "expected": expected, "hit": True})
        if len(accepted) >= REQUIRED_MAIN_COMPETING_HITS:
            break
    return accepted, {"competing_candidate_attempts": attempts, "upward_facing_candidate_count": len(candidates),
                      "accepted_competing_hit_cases": len(accepted),
                      "distinct_competing_nearest_polygons": len(nearest_polygons),
                      "competing_analytic_hit_counts": [query["expected"]["analytic_hit_count"] for query in accepted],
                      "skipped_competing_cases": dict(sorted(skipped.items()))}


def integer_equal(actual, expected):
    return type(actual) is int and actual == expected


def float32_equal(first, second):
    if type(first) not in (int, float) or type(second) not in (int, float):
        return False
    try:
        return math.isfinite(first) and math.isfinite(second) and ((first == 0 and second == 0) or f32(first) == f32(second))
    except (ValueError, OverflowError, struct.error):
        return False


def vector32_equal(actual, expected):
    return isinstance(actual, list) and len(actual) == 3 and all(float32_equal(a, b) for a, b in zip(actual, expected))


def compare(resource, source, queries, actual):
    errors, max_contact_error, max_fraction_error = [], 0.0, 0.0
    if not isinstance(actual, dict) or actual.get("format") != FORMAT or actual.get("passed") is not True:
        raise ValueError("CLI report did not declare a successful supported query batch")
    for key, expected in (("input_bytes", len(source)), ("position_count", len(resource["positions"])),
                          ("polygon_count", len(resource["polygons"])), ("node_count", len(resource["nodes"])),
                          ("query_count", len(queries))):
        if not integer_equal(actual[key], expected):
            errors.append(f"Report {key} differs")
    if actual["error"] != "":
        errors.append("Successful batch contains an error")
    results = actual["results"]
    if not isinstance(results, list) or len(results) != len(queries):
        raise ValueError("CLI did not return every query result in manifest order")
    for query, result in zip(queries, results):
        prefix = query["id"]
        if result["id"] != prefix or not vector32_equal(result["start"], query["start"]) or not vector32_equal(result["delta"], query["delta"]):
            errors.append(f"{prefix}: query identity/start/displacement differs")
        if result["ok"] is not True or result["error"] != "" or result["hit"] is not query["hit"]:
            errors.append(f"{prefix}: success/hit/error differs")
            continue
        if not integer_equal(result["source_bits"], 1 if query["hit"] else 0x80):
            errors.append(f"{prefix}: original primitive result bits differ")
        if not integer_equal(result["tested_polygons"], len(resource["polygons"])):
            errors.append(f"{prefix}: exhaustive polygon-test count differs")
        if not query["hit"]:
            if any(result[key] is not None for key in ("polygon_index", "contact", "fraction", "raw_attribute", "group", "normal")):
                errors.append(f"{prefix}: miss exposes meaningful hit-only fields")
            continue
        expected = query["expected"]
        index = expected["polygon_index"]
        if not integer_equal(result["polygon_index"], index):
            errors.append(f"{prefix}: nearest polygon index differs")
        polygon = resource["polygons"][index]
        if not integer_equal(result["raw_attribute"], polygon["attribute"]) or not integer_equal(result["group"], polygon["group"]) or not vector32_equal(result["normal"], polygon["normal"]):
            errors.append(f"{prefix}: nearest polygon raw metadata differs")
        contact = result["contact"]
        if not isinstance(contact, list) or len(contact) != 3 or any(type(value) not in (int, float) or not math.isfinite(value) for value in contact):
            errors.append(f"{prefix}: invalid hit contact")
            continue
        differences = [abs(first - second) for first, second in zip(contact, expected["contact"])]
        max_contact_error = max(max_contact_error, max(differences))
        if any(difference > tolerance for difference, tolerance in zip(differences, expected["contact_tolerances"])):
            errors.append(f"{prefix}: analytic contact exceeds declared absolute/ULP tolerance")
        fraction = result["fraction"]
        if type(fraction) not in (int, float) or not math.isfinite(fraction) or not 0 <= fraction <= 1:
            errors.append(f"{prefix}: invalid hit fraction")
            continue
        error = abs(fraction - expected["fraction"])
        max_fraction_error = max(max_fraction_error, error)
        if error > expected["fraction_tolerance"]:
            errors.append(f"{prefix}: analytic fraction exceeds contact-derived tolerance")
        axis = max(range(3), key=lambda candidate: abs(query["delta"][candidate]))
        contact_fraction = (contact[axis] - query["start"][axis]) / query["delta"][axis]
        if contact_fraction > 1 and contact[axis] == f32(query["start"][axis] + query["delta"][axis]):
            contact_fraction = 1.0
        if not math.isclose(fraction, contact_fraction, rel_tol=0, abs_tol=max(1.0e-15, 4 * math.ulp(contact_fraction))):
            errors.append(f"{prefix}: reported fraction is not the dominant-axis contact-derived fraction")
    return {"errors": errors, "maximum_contact_absolute_error": max_contact_error,
            "maximum_fraction_absolute_error": max_fraction_error}


def safe_destination(project, destination, inputs=(), *, directory=False):
    absolute, resolved = destination.absolute(), destination.resolve()
    build = (project / "build").resolve()
    if not resolved.is_relative_to(build) or resolved == build:
        raise ValueError("All oracle outputs must stay beneath the selected project's ignored build/")
    for path in (absolute, *absolute.parents):
        if path.is_symlink() or (hasattr(path, "is_junction") and path.is_junction()):
            raise ValueError("Output paths must not traverse symlinks or junctions")
    for source in inputs:
        if resolved == source.resolve() or (resolved.exists() and source.exists() and resolved.samefile(source)):
            raise ValueError("Output aliases an input, CLI executable or source script")
    if resolved.exists():
        if directory and not resolved.is_dir():
            raise ValueError("Output directory is not a directory")
        if not directory and (not resolved.is_file() or resolved.stat().st_nlink != 1):
            raise ValueError("Output must not replace a linked or nonregular file")
    return resolved


def atomic_write(project, destination, data, inputs=()):
    destination = safe_destination(project, destination, inputs)
    destination.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(dir=destination.parent, prefix="collision-query-oracle-", suffix=".tmp", delete=False) as handle:
            temporary = Path(handle.name)
            handle.write(data)
        os.replace(temporary, destination)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def manifest(queries):
    lines = ["heroes_collision_queries 1", "# Full float32 segment displacement, not endpoint or unit direction."]
    for query in queries:
        numbers = " ".join(format(value, ".9g") for value in (*query["start"], *query["delta"]))
        lines.append(f'segment "{query["id"]}" {numbers}')
    result = ("\n".join(lines) + "\n").encode("utf-8")
    if len(result) > 1024 * 1024 or not 1 <= len(queries) <= 256:
        raise ValueError("Generated query batch exceeds manifest budgets")
    return result


def load_serialization(project):
    script = project / "tests/reference_collision_oracle.py"
    return runpy.run_path(str(script), run_name="independent_collision_serialization"), script


def process_input(project, cli, input_path, directory, serialization, protected):
    if input_path.stat().st_size > serialization["MAX_BYTES"]:
        raise ValueError("Original input exceeds independent serialization oracle budget")
    source = input_path.read_bytes()
    resource = serialization["parse_reference"](source)
    triangles = prepare_triangles(resource)
    queries, coverage = generated_queries(resource, triangles)
    required_competing = REQUIRED_MAIN_COMPETING_HITS if input_path.name.casefold() == "s01.cl" else 0
    competing_coverage = {"competing_candidate_attempts": 0, "upward_facing_candidate_count": None,
                          "accepted_competing_hit_cases": 0, "distinct_competing_nearest_polygons": 0,
                          "competing_analytic_hit_counts": [], "skipped_competing_cases": {}}
    if required_competing:
        competing, competing_coverage = generated_competing_queries(resource, triangles)
        queries.extend(competing)
    coverage.update(competing_coverage, required_competing_hit_cases=required_competing,
                    total_query_count=len(queries),
                    total_hit_cases=coverage["accepted_hit_cases"] + competing_coverage["accepted_competing_hit_cases"])
    manifest_path = directory / "queries.queries"
    result_path = directory / "results.json"
    manifest_bytes = manifest(queries)
    atomic_write(project, manifest_path, manifest_bytes, protected)
    result_path = safe_destination(project, result_path, [*protected, manifest_path])
    result_path.parent.mkdir(parents=True, exist_ok=True)
    completed = subprocess.run([str(cli), "--input", str(input_path), "--queries", str(manifest_path),
                                "--report", str(result_path)], capture_output=True, timeout=60, check=False)
    errors = []
    if completed.returncode != 0:
        errors.append(f"CLI exited with code {completed.returncode}")
    if coverage["accepted_hit_cases"] < MIN_HITS:
        errors.append(f"Coverage below required {MIN_HITS} unambiguous hits")
    if coverage["accepted_miss_cases"] < TARGET_MISSES:
        errors.append(f"Coverage below required {TARGET_MISSES} clear misses")
    if coverage["accepted_competing_hit_cases"] < required_competing:
        errors.append(f"Coverage below required {required_competing} unambiguous competing-hit cases")
    comparison = {"errors": [], "maximum_contact_absolute_error": None, "maximum_fraction_absolute_error": None}
    result_hash = None
    # Do not interpret an old report left by a failing invocation as current.
    if completed.returncode == 0:
        if not result_path.is_file() or result_path.stat().st_size > 1024 * 1024:
            raise ValueError("CLI report missing or over its bounded JSON budget")
        result_bytes = result_path.read_bytes()
        result_hash = sha256(result_bytes)
        actual = json.loads(result_bytes.decode("utf-8-sig"), object_pairs_hook=serialization["unique_object"],
                            parse_constant=serialization["invalid_constant"])
        comparison = compare(resource, source, queries, actual)
        errors.extend(comparison["errors"])
    else:
        atomic_write(project, directory / "cli-error.log", completed.stdout + completed.stderr, protected)
    gaps = [query["expected"]["nearest_fraction_gap"] for query in queries
            if query["hit"] and query["expected"]["nearest_fraction_gap"] is not None]
    tolerances = [value for query in queries if query["hit"] for value in query["expected"]["contact_tolerances"]]
    summary = {"schema_version": 1, "input_name": input_path.name, "input_sha256": sha256(source),
               "input_bytes": len(source), "position_count": len(resource["positions"]),
               "polygon_count": len(resource["polygons"]), "node_count": len(resource["nodes"]),
               "manifest_sha256": sha256(manifest_bytes), "cli_report_sha256": result_hash,
               "passed": not errors, **coverage,
               "minimum_accepted_nearest_fraction_gap": min(gaps, default=None),
               "contact_absolute_tolerance_floor": CONTACT_ABSOLUTE_FLOOR, "contact_ulp_multiplier": CONTACT_ULPS,
               "minimum_contact_tolerance": min(tolerances, default=None), "maximum_contact_tolerance": max(tolerances, default=None),
               **comparison, "errors": errors}
    atomic_write(project, directory / "oracle.json", (json.dumps(summary, indent=2, allow_nan=False) + "\n").encode("utf-8"),
                 [*protected, manifest_path, result_path])
    return summary


def self_test():
    triangle = {"positions": [[0.0, 0.0, 0.0], [0.0, 0.0, 2.0], [2.0, 0.0, 0.0]],
                "polygons": [{"indices": [0, 1, 2], "normal": [0.0, 1.0, 0.0], "attribute": 7, "group": 2}],
                "nodes": [{}]}
    triangles = prepare_triangles(triangle)
    start, delta = vector32((0.5, 1, 0.5)), vector32((0, -2, 0))
    hits, uncertain = analyse(start, delta, triangles)
    assert len(hits) == 1 and hits[0]["fraction"] == 0.5 and hits[0]["contact"] == (0.5, 0.0, 0.5)
    expected, reason = qualify_hit(start, delta, hits, uncertain)
    assert expected and reason is None
    for position, displacement in (((0.5, -1, 0.5), (0, 2, 0)), ((0.5, 1, 0.5), (0, 0, 0)),
                                    ((3, 1, 3), (0, -2, 0)), ((0.5, 1, 0.5), (0, -0.5, 0))):
        assert not analyse(vector32(position), vector32(displacement), triangles)[0]
    for position, displacement in (((0, 1, 0), (0, -2, 0)), ((0.5, 1, 0.5), (0, -1, 0))):
        edge_hits, edge_uncertain = analyse(vector32(position), vector32(displacement), triangles)
        assert edge_hits and qualify_hit(vector32(position), vector32(displacement), edge_hits, edge_uncertain)[0] is None
    duplicated = prepare_triangles({**triangle, "polygons": triangle["polygons"] * 2})
    duplicate_hits, uncertain = analyse(start, delta, duplicated)
    assert len(duplicate_hits) == 2 and qualify_hit(start, delta, duplicate_hits, uncertain)[0] is None
    # Exact float32 inputs whose independently evaluated determinant is just
    # below the source cutoff, while source-ordered rounded products cross it.
    # This is a quarantined ambiguity case, never a verified clear miss/hit.
    a, b, d = 3.7977185249328613, 1.479825496673584, 1.7793718143366277e-05
    assert all(f32(value) == value for value in (a, b, d))
    cutoff_resource = {"positions": [[0.0, 0.0, 0.0], [0.0, 0.0, b], [a, 0.0, 0.0]],
                       "polygons": [{"indices": [0, 1, 2]}]}
    cutoff_start, cutoff_delta = vector32((a / 4, d / 2, b / 4)), vector32((0, -d, 0))
    assert d * (a * b) < DETERMINANT_THRESHOLD <= f32(b * f32(d * a))
    cutoff_hits, cutoff_uncertain = analyse(cutoff_start, cutoff_delta, prepare_triangles(cutoff_resource))
    assert not cutoff_hits and cutoff_uncertain == [(0.0, "determinant_threshold")]
    # Exercise both sides of the uncertainty band. The generator only accepts
    # a clear miss when both returned lists are empty.
    unit_triangle = prepare_triangles({"positions": [[0, 0, 0], [0, 0, 1], [1, 0, 0]],
                                       "polygons": [{"indices": [0, 1, 2]}]})
    for scale in (0.125, 0.5, 0.999999, 1.0, 1.000001, 2.0, 8.0):
        displacement = f32(DETERMINANT_THRESHOLD * scale)
        band_hits, band_uncertain = analyse(vector32((0.25, displacement / 2, 0.25)),
                                           vector32((0, -displacement, 0)), unit_triangle)
        assert band_uncertain and any(reason == "determinant_threshold" for _, reason in band_uncertain)
    layered = copy.deepcopy(triangle)
    layered["positions"] += [[x, y - 0.5, z] for x, y, z in triangle["positions"]]
    layered["polygons"].insert(0, {"indices": [3, 4, 5], "normal": [0, 1, 0], "attribute": 8, "group": 3})
    layer_hits, _ = analyse(start, delta, prepare_triangles(layered))
    assert [hit["polygon_index"] for hit in layer_hits] == [1, 0]
    competing_resource = {"positions": [], "polygons": []}
    for column in range(4):
        for height in (0.0, 1.0):
            base = len(competing_resource["positions"])
            competing_resource["positions"].extend([[column * 4.0, height, 0.0],
                [column * 4.0, height, 2.0], [column * 4.0 + 2.0, height, 0.0]])
            competing_resource["polygons"].append({"indices": [base, base + 1, base + 2]})
    competing_queries, competing_coverage = generated_competing_queries(competing_resource, prepare_triangles(competing_resource))
    assert len(competing_queries) == REQUIRED_MAIN_COMPETING_HITS
    assert competing_coverage["distinct_competing_nearest_polygons"] == 4
    assert competing_coverage["competing_analytic_hit_counts"] == [2] * 4
    assert all(query["expected"]["nearest_fraction_gap"] > 0 for query in competing_queries)
    query = {"id": "authored", "start": start, "delta": delta, "hit": True, "expected": expected}
    actual = {"format": FORMAT, "passed": True, "input_bytes": 0, "position_count": 3, "polygon_count": 1,
              "node_count": 1, "query_count": 1, "error": "", "results": [{"id": "authored", "start": list(start),
              "delta": list(delta), "ok": True, "hit": True, "source_bits": 1, "tested_polygons": 1, "error": "",
              "polygon_index": 0, "contact": [0.5, 0, 0.5], "fraction": 0.5, "raw_attribute": 7, "group": 2, "normal": [0, 1, 0]}]}
    assert not compare(triangle, b"", [query], actual)["errors"]
    mutations = (("polygon_index", 1), ("raw_attribute", 8), ("group", 3), ("normal", [0, -1, 0]),
                 ("source_bits", 128), ("tested_polygons", 0), ("contact", [0.6, 0, 0.5]),
                 ("fraction", 0.6), ("hit", False), ("start", [0.6, 1, 0.5]))
    for key, value in mutations:
        changed = copy.deepcopy(actual)
        changed["results"][0][key] = value
        assert compare(triangle, b"", [query], changed)["errors"]
    assert f32(float(format(f32(1 / 3), ".9g"))) == f32(1 / 3)
    assert ulp32(1.0) == 2 ** -23 and ulp32(0) == 2 ** -149
    assert not float32_equal(True, 1.0)
    text = manifest([query]).decode("utf-8")
    assert text.startswith("heroes_collision_queries 1\n") and 'segment "authored"' in text
    print("Collision query oracle authored self-test: analytic direction, boundaries, two-sided cutoff ambiguity quarantine, nearest ordering, ties, metadata/contact mutations and float32 serialization passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-root", type=Path, default=ROOT)
    parser.add_argument("--cli", type=Path)
    parser.add_argument("--input", type=Path, action="append")
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        if args.cli or args.input or args.output_dir:
            parser.error("--self-test is a standalone mode")
        self_test()
        return 0
    if args.cli is None or args.output_dir is None:
        parser.error("Actual comparison requires --cli and --output-dir beneath the project's ignored build/")
    project = args.project_root.resolve()
    cli = args.cli.resolve()
    inputs = args.input or [project / "orig/G9SE8P/disc/files/collisions" / name for name in ("s01_wt.cl", "s01_xx.cl", "s01.cl")]
    inputs = [path.resolve() for path in inputs]
    if not cli.is_file():
        raise ValueError("Query CLI executable is missing")
    if len(inputs) > 8 or len({path.stem.casefold() for path in inputs}) != len(inputs):
        raise ValueError("Input count exceeds batch budget or case-insensitive output stems collide")
    serialization, serialization_script = load_serialization(project)
    protected = [*inputs, cli, Path(__file__).resolve(), serialization_script]
    directory = safe_destination(project, args.output_dir, protected, directory=True)
    summaries = []
    for path in inputs:
        summary = process_input(project, cli, path, directory / path.stem, serialization, protected)
        summaries.append(summary)
        print(f"Independent query comparison: {path.name}, {summary['accepted_hit_cases']} distinct-polygon hits, "
              f"{summary['accepted_miss_cases']} misses, {summary['accepted_competing_hit_cases']} competing-hit cases, "
              f"{len(summary['errors'])} discrepancies")
    summary = {"schema_version": 1, "check": "Independent binary64 plane/barycentric oracle versus reconstructed primitive and host nearest selection",
               "corroborating_upstream_commit": UPSTREAM_COMMIT, "passed": all(item["passed"] for item in summaries),
               "oracle_sha256": sha256(Path(__file__).read_bytes()), "cli_sha256": sha256(cli.read_bytes()),
               "minimum_hits_per_resource": MIN_HITS, "required_misses_per_resource": TARGET_MISSES,
               "maximum_candidate_attempts_per_resource": MAX_ATTEMPTS,
               "required_main_competing_hit_cases": REQUIRED_MAIN_COMPETING_HITS,
               "maximum_competing_candidate_attempts": MAX_COMPETING_ATTEMPTS, "inputs": summaries}
    atomic_write(project, directory / "summary.json", (json.dumps(summary, indent=2, allow_nan=False) + "\n").encode("utf-8"), protected)
    return 0 if summary["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
