"""Independent raw-slot partition versus original SET communication rebuild.

Only authored code/fixtures are embedded. Actual query and full chain reports
are emitted only below the selected project's ignored build/.
"""
from __future__ import annotations

import argparse
from collections import Counter
import copy
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM_COMMIT = "2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208"
SOURCE_NAME = "src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp"
SOURCE_SHA256 = "b2745c19d341835e127abc727a911cf9530194caa8af545d0786481911b3cf9d"
FORMAT = "sonic-heroes-set-communication-v1"
MODE = "serialized-condition-replay"
POLICY = "authored data interpretation; no original activation or spawning"
SLOT_COUNT, SLOT_BYTES, NO_SLOT = 2048, 48, 65535
MAX_INPUT_BYTES = MAX_REPORT_BYTES = 4 * 1024 * 1024


def digest(data):
    return hashlib.sha256(data).hexdigest()


def same_integer(expected, actual):
    return type(actual) is int and expected == actual


def partition(raw_slots):
    """Stable buckets over ALL raw slots, without object-list/type filtering."""
    if len(raw_slots) != SLOT_COUNT or any(len(slot) != SLOT_BYTES for slot in raw_slots):
        raise ValueError("Independent replay requires all 2048 complete raw slots")
    buckets = [[] for _ in range(256)]
    present = eligible_zero_object_id = 0
    for index, record in enumerate(raw_slots):
        object_present = record[0x28:0x2a] != b"\0\0"
        present += object_present
        condition = int.from_bytes(record[0x18:0x1c], "big")
        if condition & 1:
            buckets[record[0x2a]].append(index)
            eligible_zero_object_id += not object_present
    return buckets, {"slot_count": SLOT_COUNT, "serialized_present_count": present,
                     "eligible_slot_count": sum(map(len, buckets)),
                     "eligible_zero_object_id_slot_count": eligible_zero_object_id,
                     "nonempty_id_count": sum(bool(bucket) for bucket in buckets),
                     "maximum_chain_length": max(map(len, buckets))}


def manifest():
    return ("heroes_set_communication_queries 1\n" +
            "".join(f"id {identifier}\n" for identifier in range(256))).encode()


def compare(raw_slots, input_bytes, report):
    buckets, counts = partition(raw_slots)
    errors = []
    if not isinstance(report, dict):
        return ["Report must be a JSON object"]
    for key, expected in (("format", FORMAT), ("mode", MODE), ("policy", POLICY), ("error", "")):
        if report.get(key) != expected:
            errors.append(f"Root {key} differs")
    if report.get("passed") is not True:
        errors.append("Batch did not declare complete success")
    for key, expected in (("input_bytes", input_bytes), ("slot_count", SLOT_COUNT),
                          ("query_count", 256), ("condition_flags_offset", 24),
                          ("communication_id_offset", 42), ("no_slot", NO_SLOT),
                          *((key, counts[key]) for key in
                            ("serialized_present_count", "eligible_slot_count", "eligible_zero_object_id_slot_count"))):
        if not same_integer(expected, report.get(key)):
            errors.append(f"Root {key} differs")
    results = report.get("results")
    if not isinstance(results, list) or len(results) != 256:
        return errors + ["Report does not contain the complete 256-ID query domain"]
    for identifier, (expected_slots, row) in enumerate(zip(buckets, results)):
        label = f"ID {identifier}"
        if not isinstance(row, dict) or not same_integer(identifier, row.get("communication_id")) or row.get("ok") is not True or row.get("error") != "":
            errors.append(f"{label}: identity/success/error differs")
            continue
        expected_head = expected_slots[0] if expected_slots else NO_SLOT
        expected_tail = expected_slots[-1] if expected_slots else NO_SLOT
        if not same_integer(expected_head, row.get("head")) or not same_integer(expected_tail, row.get("tail")):
            errors.append(f"{label}: head/tail endpoint differs")
        entries = row.get("entries")
        if not isinstance(entries, list) or len(entries) != len(expected_slots):
            errors.append(f"{label}: complete ordered membership count differs")
            continue
        for index, (slot, entry) in enumerate(zip(expected_slots, entries)):
            previous = expected_slots[index - 1] if index else NO_SLOT
            following = expected_slots[index + 1] if index + 1 < len(expected_slots) else NO_SLOT
            if not isinstance(entry, dict) or any(not same_integer(expected, entry.get(key)) for key, expected in
                                                  (("slot", slot), ("previous", previous), ("next", following))):
                errors.append(f"{label}: ordered slot or bidirectional links differ at entry {index}")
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
    raw = [bytearray(SLOT_BYTES) for _ in range(SLOT_COUNT)]
    for index, flags, identifier, object_id in ((0, 1, 7, 0), (499, 0x80000001, 7, 3),
                                               (2047, 1, 7, 0x200), (42, 1, 255, 0),
                                               (777, 1, 0, 1), (100, 2, 7, 1),
                                               (5, 0x01000000, 255, 0)):
        raw[index][24:28] = flags.to_bytes(4, "big")
        raw[index][40:42] = object_id.to_bytes(2, "big")
        raw[index][42] = identifier
    raw = [bytes(slot) for slot in raw]
    buckets, counts = partition(raw)
    assert buckets[7] == [0, 499, 2047] and buckets[255] == [42] and buckets[0] == [777]
    assert buckets[128] == [] and counts["eligible_slot_count"] == 5 and counts["eligible_zero_object_id_slot_count"] == 2
    report = {"format": FORMAT, "mode": MODE, "policy": POLICY, "passed": True, "error": "",
              "input_bytes": SLOT_COUNT * SLOT_BYTES, "query_count": 256,
              "condition_flags_offset": 24, "communication_id_offset": 42, "no_slot": NO_SLOT,
              **{key: counts[key] for key in ("slot_count", "serialized_present_count", "eligible_slot_count", "eligible_zero_object_id_slot_count")},
              "results": []}
    for identifier, slots in enumerate(buckets):
        report["results"].append({"communication_id": identifier, "ok": True, "error": "",
                                   "head": slots[0] if slots else NO_SLOT, "tail": slots[-1] if slots else NO_SLOT,
                                   "entries": [{"slot": slot, "previous": slots[index - 1] if index else NO_SLOT,
                                                "next": slots[index + 1] if index + 1 < len(slots) else NO_SLOT}
                                               for index, slot in enumerate(slots)]})
    assert not compare(raw, SLOT_COUNT * SLOT_BYTES, report)
    for mutate in (lambda data: data["results"][7]["entries"].reverse(),
                   lambda data: data["results"][7]["entries"][0].__setitem__("previous", 0),
                   lambda data: data["results"][0].__setitem__("head", False),
                   lambda data: data.__setitem__("mode", "original-activation"),
                   lambda data: data["results"].pop()):
        damaged = copy.deepcopy(report)
        mutate(damaged)
        assert compare(raw, SLOT_COUNT * SLOT_BYTES, damaged)
    assert len(manifest().splitlines()) == 257 and manifest().endswith(b"id 255\n")
    with tempfile.TemporaryDirectory(prefix="heroes-set-communication-oracle-") as temporary:
        project = Path(temporary)
        folder = project / "build/evidence"
        folder.mkdir(parents=True)
        original = folder / "summary.json"
        original.write_bytes(b"authored-protected-input")
        safe = folder / "not-created/output.json"
        for alias in (original, original.with_name("SUMMARY.JSON")):
            try:
                preflight_outputs(project, (safe, alias), (original,))
            except ValueError:
                pass
            else:
                raise AssertionError("Protected aggregate/case-only alias accepted")
            assert original.read_bytes() == b"authored-protected-input" and not safe.parent.exists()
    print("SET communication oracle self-test: BE flags, all-slot stable partition, IDs0/255, zero-object-ID eligibility, endpoints/links, strict integers, mutations and protected-output preflight passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project-root", type=Path, default=ROOT)
    parser.add_argument("--cli", type=Path)
    parser.add_argument("--output-dir", type=Path)
    parser.add_argument("--input", type=Path, action="append")
    parser.add_argument("--self-test", action="store_true")
    parser.add_argument("--generation-only", action="store_true")
    args = parser.parse_args()
    if args.self_test:
        self_test()
        return
    project = args.project_root.resolve()
    source_path = project / "upstream" / SOURCE_NAME
    parser_path = project / "tests/reference_set_oracle.py"
    if digest(source_path.read_bytes().replace(b"\r\n", b"\n")) != SOURCE_SHA256:
        raise ValueError("Pinned reconstructed communication-rebuild source differs")
    parse = runpy.run_path(str(parser_path))["parse_reference"]
    inputs = args.input or [project / "orig/G9SE8P/disc/files" / f"s01_{suffix}.bin"
                           for suffix in ("P1", "P2", "P3", "P4", "P5", "PB", "DB")]
    inputs = [path.resolve() for path in inputs]
    if not 1 <= len(inputs) <= 8 or len({path.stem.casefold() for path in inputs}) != len(inputs):
        raise ValueError("Require1..8 inputs with distinct case-insensitive stems")
    if not args.generation_only and (args.cli is None or args.output_dir is None):
        raise ValueError("Execution requires --cli and --output-dir")
    output = output_scope(project, args.output_dir) if not args.generation_only else None
    cli = args.cli.resolve() if args.cli else None
    if not args.generation_only and not cli.is_file():
        raise ValueError("Selected communication diagnostic executable must exist")
    protected = (*inputs, Path(__file__).resolve(), parser_path.resolve(), source_path.resolve())
    if cli is not None:
        protected += (cli,)
    payload = manifest()
    plans, output_paths = [], []
    if output is not None:
        output_paths.append(output / "summary.json")
    for path in inputs:
        with path.open("rb") as stream:
            raw = stream.read(MAX_INPUT_BYTES + 1)
        if len(raw) > MAX_INPUT_BYTES:
            raise ValueError("SET input exceeds the independent reader byte budget")
        reference = parse(raw)
        buckets, coverage = partition(reference["raw_slots"])
        summary = {"input_name": path.name, "input_sha256": digest(raw), "input_bytes": len(raw),
                   "query_count": 256, "manifest_sha256": digest(payload), **coverage,
                   "executed": False, "passed": False, "errors": []}
        plans.append((path, reference, summary))
        if output is not None:
            folder = output / path.stem
            output_paths.extend(folder / name for name in ("ids.queries", "results.json", "oracle.json", "cli-error.log"))
    if output is not None:
        preflight_outputs(project, output_paths, protected)
    guard = lambda path: guard_output(project, path, protected)
    summaries = []
    for path, reference, summary in plans:
        if output is not None:
            folder = output_scope(project, output / path.stem)
            query_path, result_path = folder / "ids.queries", folder / "results.json"
            write_atomic(query_path, payload, guard)
            guard(result_path)
            result = subprocess.run([str(cli), "--input", str(path), "--queries", str(query_path),
                                     "--report", str(result_path), "--mode", MODE],
                                    capture_output=True, timeout=30, check=False)
            if result.returncode != 0:
                write_atomic(folder / "cli-error.log", result.stdout + result.stderr, guard)
                raise ValueError(f"Communication replay failed for {path.name}; current/stale report cannot pass")
            if not result_path.is_file() or result_path.stat().st_size > MAX_REPORT_BYTES:
                raise ValueError("Missing or oversized communication replay report")
            with result_path.open("rb") as stream:
                report_bytes = stream.read(MAX_REPORT_BYTES + 1)
            if len(report_bytes) > MAX_REPORT_BYTES:
                raise ValueError("Communication replay report grew beyond its byte budget")
            errors = compare(reference["raw_slots"], reference["input_bytes"], json.loads(report_bytes))
            summary.update(executed=True, passed=not errors, errors=errors,
                           cli_report_sha256=digest(report_bytes))
            write_atomic(folder / "oracle.json", (json.dumps(summary, indent=2) + "\n").encode(), guard)
        summaries.append(summary)
        print(f"{path.name}: 256 IDs, {summary['eligible_slot_count']} eligible raw slots, {summary['nonempty_id_count']} nonempty lists; " +
              (f"{len(summary['errors'])} discrepancies" if summary["executed"] else "generated only, not executed"))
    if output is not None:
        summary = {"schema_version": 1, "check": "Independent raw-slot partition versus original SET communication rebuild",
                   "mode": MODE, "policy": POLICY, "upstream_commit": UPSTREAM_COMMIT,
                   "source_sha256": SOURCE_SHA256, "oracle_sha256": digest(Path(__file__).read_bytes()),
                   "cli_sha256": digest(cli.read_bytes()), "passed": all(item["passed"] for item in summaries),
                   "total_queries": sum(item["query_count"] for item in summaries),
                   "total_eligible_slots": sum(item["eligible_slot_count"] for item in summaries),
                   "inputs": summaries}
        write_atomic(output / "summary.json", (json.dumps(summary, indent=2) + "\n").encode(), guard)
        if not summary["passed"]:
            raise SystemExit(1)


if __name__ == "__main__":
    main()
