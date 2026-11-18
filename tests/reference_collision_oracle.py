"""Independent bounded BE .cl parser and complete local-dump comparison.

Authored from the serialized contract corroborated by pinned public upstream
source. This is a serialization proof, not original collision execution. No
game bytes, decoded asset arrays, SDK code or upstream implementation is embedded.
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
import struct
import tempfile

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM_COMMIT = "2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208"
FORMAT = "sonic-heroes-collision-v1"
MAX_BYTES = 16 * 1024 * 1024
MAX_DUMP_BYTES = 128 * 1024 * 1024
MAX_REFERENCE_OCCURRENCES = 1_000_000
MAX_DEPTH = 15
HEADER_SIZE, NODE_SIZE, POLYGON_SIZE, POSITION_SIZE = 40, 32, 32, 12


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def float32_equal(first, second) -> bool:
    """Exact finite binary32 agreement; semantic signed zero is immaterial."""
    if type(first) not in (int, float) or type(second) not in (int, float):
        return False
    try:
        if not math.isfinite(first) or not math.isfinite(second):
            return False
        return (first == 0 and second == 0) or struct.pack(">f", first) == struct.pack(">f", second)
    except (ValueError, OverflowError, struct.error):
        return False


def checked_range(offset: int, count: int, stride: int, size: int, label: str):
    if offset < HEADER_SIZE or count < 0 or offset > size or count > (size - offset) // stride:
        raise ValueError(f"{label} crosses input boundary")
    return offset, offset + count * stride


def overlaps(first, second) -> bool:
    return first[0] < second[1] and second[0] < first[1]


def decode_references(data: bytes, count: int, word: int) -> list[int]:
    """Caller bounds external storage first; external u16 values are unmasked."""
    if count == 0:
        return []
    if count == 1:
        return [word & 0x7FFF]
    if count == 2:
        return [word & 0x7FFF, (word >> 16) & 0x7FFF]
    return list(struct.unpack_from(f">{count}H", data, word))


def validate_tree(nodes):
    """Iterative traversal is bounded by node count, including malformed cycles."""
    if not nodes:
        raise ValueError("Collision tree requires a root node")
    if nodes[0]["parent"] != 0 or nodes[0]["depth"] != 0:
        raise ValueError("Root parent/depth must be zero in the supported tree contract")
    visited = set()
    pending = [0]
    while pending:
        index = pending.pop()
        if index in visited:
            raise ValueError("Child cycle or multiply reached node")
        visited.add(index)
        node = nodes[index]
        child = node["first_child"]
        if child:
            if child + 3 >= len(nodes):
                raise ValueError("Four-child group crosses node table")
            for child_index in range(child, child + 4):
                if nodes[child_index]["parent"] != index or nodes[child_index]["depth"] != node["depth"] + 1:
                    raise ValueError("Child parent/depth disagreement")
                pending.append(child_index)
    if len(visited) != len(nodes):
        raise ValueError("Unreachable serialized tree node")


def parse_reference(data: bytes, *, reference_budget=MAX_REFERENCE_OCCURRENCES):
    if not HEADER_SIZE <= len(data) <= MAX_BYTES:
        raise ValueError("Collision input exceeds bounded complete-header contract")
    fields = struct.unpack_from(">4I4f4H", data)
    header = dict(zip(("file_size", "node_offset", "polygon_offset", "position_offset"), fields[:4]))
    header.update(root_center=list(fields[4:7]), root_length=fields[7], max_depth=fields[8],
                  polygon_count=fields[9], position_count=fields[10], node_count=fields[11])
    if header["file_size"] != len(data):
        raise ValueError("Declared file size differs from actual input length")
    if not all(math.isfinite(value) for value in fields[4:8]) or header["root_length"] <= 0:
        raise ValueError("Nonfinite root metadata or nonpositive root length")
    if header["max_depth"] > MAX_DEPTH:
        raise ValueError("Header depth exceeds supported 16-entry upstream depth array")
    if not all(header[name] for name in ("position_count", "polygon_count", "node_count")):
        raise ValueError("Supported collision resource requires nonempty fixed tables")
    fixed_ranges = []
    for label, stride in (("node", NODE_SIZE), ("polygon", POLYGON_SIZE), ("position", POSITION_SIZE)):
        offset = header[f"{label}_offset"]
        if offset % 4:
            raise ValueError(f"Unaligned {label} table")
        extent = checked_range(offset, header[f"{label}_count"], stride, len(data), label)
        if any(overlaps(extent, previous) for previous in fixed_ranges):
            raise ValueError("Fixed tables overlap")
        fixed_ranges.append(extent)
    positions = []
    for index in range(header["position_count"]):
        position = list(struct.unpack_from(">3f", data, header["position_offset"] + index * POSITION_SIZE))
        if not all(math.isfinite(value) for value in position):
            raise ValueError("Nonfinite position")
        positions.append(position)
    polygons = []
    for index in range(header["polygon_count"]):
        offset = header["polygon_offset"] + index * POLYGON_SIZE
        values = struct.unpack_from(">6H3fIH2B", data, offset)
        polygon = {"indices": list(values[:3]), "neighbors": list(values[3:6]),
                   "normal": list(values[6:9]), "attribute": values[9], "group": values[10],
                   "reserved": list(values[11:13])}
        if any(value >= len(positions) for value in polygon["indices"]):
            raise ValueError("Polygon position index outside complete position table")
        if any(value != 0xFFFF and value >= header["polygon_count"] for value in polygon["neighbors"]):
            raise ValueError("Polygon neighbor outside polygon table")
        if not all(math.isfinite(value) for value in polygon["normal"]):
            raise ValueError("Nonfinite stored normal")
        polygons.append(polygon)
    nodes, external_ranges = [], []
    total_references = 0
    for index in range(header["node_count"]):
        offset = header["node_offset"] + index * NODE_SIZE
        values = struct.unpack_from(">8HI2HB7B", data, offset)
        node = {"number": values[0], "parent": values[1], "first_child": values[2],
                "neighbors": list(values[3:7]), "reference_count": values[7],
                "raw_reference_word": values[8], "grid_x": values[9], "grid_z": values[10],
                "depth": values[11], "reserved": list(values[12:19])}
        if node["number"] != index or node["parent"] >= header["node_count"]:
            raise ValueError("Node number or parent outside node table")
        if any(value >= header["node_count"] for value in node["neighbors"]):
            raise ValueError("Node neighbor outside node table; no polygon sentinel rule is assumed")
        if node["depth"] > MAX_DEPTH:
            raise ValueError("Stored node depth exceeds supported depth array")
        count, word = node["reference_count"], node["raw_reference_word"]
        total_references += count
        if total_references > reference_budget:
            raise ValueError("Total node polygon-reference occurrence budget exceeded")
        if count >= 3:
            extent = checked_range(word, count, 2, len(data), "External reference list")
            if word % 2 or any(overlaps(extent, fixed) for fixed in fixed_ranges):
                raise ValueError("External reference list unaligned or overlaps fixed tables")
            external_ranges.append(extent)
        node["references"] = decode_references(data, count, word)
        if any(value >= len(polygons) for value in node["references"]):
            raise ValueError("Node polygon reference outside complete polygon table")
        nodes.append(node)
    validate_tree(nodes)
    covered = [(0, HEADER_SIZE), *fixed_ranges, *external_ranges]
    merged = []
    for begin, end in sorted(covered):
        if merged and begin <= merged[-1][1]:
            merged[-1] = (merged[-1][0], max(end, merged[-1][1]))
        else:
            merged.append((begin, end))
    unknown_ranges = []
    previous = 0
    for begin, end in merged:
        if begin > previous:
            unknown_ranges.append((previous, begin))
        previous = end
    if previous < len(data):
        unknown_ranges.append((previous, len(data)))
    return {"format": FORMAT, "header": header, "positions": positions, "polygons": polygons,
            "nodes": nodes, "external_ranges": external_ranges, "unknown_ranges": unknown_ranges}


def integers_equal(expected, actual) -> bool:
    if isinstance(expected, list):
        return isinstance(actual, list) and len(expected) == len(actual) and all(
            integers_equal(first, second) for first, second in zip(expected, actual))
    return type(actual) is int and actual == expected


def floats_equal(expected, actual) -> bool:
    return isinstance(actual, list) and len(expected) == len(actual) and all(
        float32_equal(first, second) for first, second in zip(expected, actual))


def byte_array(value, length: int, label: str) -> bytes:
    if not isinstance(value, list) or len(value) != length or any(
            type(item) is not int or not 0 <= item <= 255 for item in value):
        raise ValueError(f"Invalid {label} byte array")
    return bytes(value)


def compare(reference, port, source: bytes):
    if not isinstance(port, dict) or port.get("format") != FORMAT:
        raise ValueError("Missing or unsupported collision dump format")
    errors = []
    expected_header, actual_header = reference["header"], port["header"]
    scalar_fields = ("file_size", "node_offset", "polygon_offset", "position_offset", "max_depth",
                     "polygon_count", "position_count", "node_count")
    differing_header = sum(not integers_equal(expected_header[name], actual_header[name]) for name in scalar_fields)
    differing_header += not floats_equal(expected_header["root_center"], actual_header["root_center"])
    differing_header += not float32_equal(expected_header["root_length"], actual_header["root_length"])
    if differing_header:
        errors.append("Header scalar fields, offsets or root floats differ")
    for name in ("positions", "polygons", "nodes"):
        if not isinstance(port[name], list) or len(port[name]) != len(reference[name]):
            raise ValueError(f"Dump must contain every {name} record in serialized order")
    differing_positions = sum(not floats_equal(expected, actual) for expected, actual in zip(
        reference["positions"], port["positions"]))
    polygon_fields = ("indices", "neighbors", "attribute", "group", "reserved")
    differing_polygons = sum(any(not integers_equal(expected[name], actual[name]) for name in polygon_fields)
                             or not floats_equal(expected["normal"], actual["normal"])
                             for expected, actual in zip(reference["polygons"], port["polygons"]))
    node_fields = ("number", "parent", "first_child", "neighbors", "reference_count", "raw_reference_word",
                   "grid_x", "grid_z", "depth", "reserved", "references")
    differing_nodes = sum(any(not integers_equal(expected[name], actual[name]) for name in node_fields)
                         for expected, actual in zip(reference["nodes"], port["nodes"]))
    if differing_positions:
        errors.append("Position float32 values or serialized order differ")
    if differing_polygons:
        errors.append("Polygon indices, adjacency, normal, attributes, group or reserved bytes differ")
    if differing_nodes:
        errors.append("Node metadata, raw word, reserved bytes or decoded reference list differ")
    raw = byte_array(port["raw_bytes"], len(source), "complete raw input")
    differing_raw = sum(first != second for first, second in zip(source, raw))
    if differing_raw:
        errors.append("Complete raw-byte preservation differs")
    # Re-encode decoded fields separately from raw_bytes. Unknown bytes are not
    # inferred here; their exact preservation is established by raw comparison.
    semantic = bytearray(source)
    zero_sign_variations = 0

    def pack_floats(offset, values):
        nonlocal zero_sign_variations
        for axis, value in enumerate(values):
            encoded = struct.pack(">f", value)
            begin = offset + axis * 4
            original = source[begin:begin + 4]
            if value == 0 and struct.unpack(">f", original)[0] == 0 and encoded != original:
                encoded = original
                zero_sign_variations += 1
            semantic[begin:begin + 4] = encoded

    # Reject malformed field types before packing; reported disagreements are
    # sufficient to fail without risking unconstrained reconstruction offsets.
    semantic_differences = None
    if not (differing_header or differing_positions or differing_polygons or differing_nodes):
        struct.pack_into(">4I", semantic, 0, *(actual_header[name] for name in scalar_fields[:4]))
        pack_floats(16, actual_header["root_center"] + [actual_header["root_length"]])
        struct.pack_into(">4H", semantic, 32, *(actual_header[name] for name in (
            "max_depth", "polygon_count", "position_count", "node_count")))
        for index, position in enumerate(port["positions"]):
            pack_floats(expected_header["position_offset"] + index * POSITION_SIZE, position)
        for index, polygon in enumerate(port["polygons"]):
            offset = expected_header["polygon_offset"] + index * POLYGON_SIZE
            struct.pack_into(">6H", semantic, offset, *polygon["indices"], *polygon["neighbors"])
            pack_floats(offset + 12, polygon["normal"])
            struct.pack_into(">IH2B", semantic, offset + 24, polygon["attribute"], polygon["group"], *polygon["reserved"])
        for index, node in enumerate(port["nodes"]):
            offset = expected_header["node_offset"] + index * NODE_SIZE
            struct.pack_into(">8HI2HB7B", semantic, offset, node["number"], node["parent"], node["first_child"],
                             *node["neighbors"], node["reference_count"], node["raw_reference_word"],
                             node["grid_x"], node["grid_z"], node["depth"], *node["reserved"])
            if node["reference_count"] >= 3:
                struct.pack_into(f">{node['reference_count']}H", semantic, node["raw_reference_word"], *node["references"])
        semantic_differences = sum(first != second for first, second in zip(source, semantic))
        if semantic_differences:
            errors.append("Decoded-field semantic byte reconstruction differs")
    return {"errors": errors, "differing_header_fields": differing_header,
            "differing_positions": differing_positions, "differing_polygons": differing_polygons,
            "differing_nodes": differing_nodes, "differing_raw_bytes": differing_raw,
            "differing_semantic_bytes": semantic_differences, "json_zero_sign_variations": zero_sign_variations,
            "raw_roundtrip_sha256": sha256(raw)}


def aggregate(reference, source: bytes):
    header, polygons, nodes = reference["header"], reference["polygons"], reference["nodes"]
    references = [value for node in nodes for value in node["references"]]
    unknown = reference["unknown_ranges"]
    external = reference["external_ranges"]
    return {"input_bytes": len(source), "input_sha256": sha256(source),
            "position_count": len(reference["positions"]), "polygon_count": len(polygons), "node_count": len(nodes),
            "header_depth": header["max_depth"], "deepest_node": max(node["depth"] for node in nodes),
            "table_ranges": {label: [header[f"{label}_offset"], header[f"{label}_offset"] + header[f"{label}_count"] * stride]
                             for label, stride in (("node", 32), ("polygon", 32), ("position", 12))},
            "reference_occurrences": len(references), "referenced_polygon_count": len(set(references)),
            "reference_count_categories": dict(Counter(str(min(node["reference_count"], 3)) for node in nodes)),
            "external_reference_offset_min": min((item[0] for item in external), default=None),
            "external_reference_end_max": max((item[1] for item in external), default=None),
            "external_reference_odd_offset_count": sum(begin % 2 for begin, _ in external),
            "polygon_reserved_nonzero_bytes": sum(value != 0 for polygon in polygons for value in polygon["reserved"]),
            "node_reserved_nonzero_bytes": sum(value != 0 for node in nodes for value in node["reserved"]),
            "unknown_byte_count": sum(end - begin for begin, end in unknown),
            "unknown_nonzero_bytes": sum(value != 0 for begin, end in unknown for value in source[begin:end]),
            "attribute_histogram": dict(sorted(Counter(f"0x{polygon['attribute']:08x}" for polygon in polygons).items())),
            "group_count": len({polygon["group"] for polygon in polygons})}


def unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError("Duplicate JSON object key")
        result[key] = value
    return result


def invalid_constant(value):
    raise ValueError(f"Nonstandard/nonfinite JSON constant {value}")


def write_report(destination: Path, report, inputs):
    """Atomic metadata-only report; forbid linked files and aliases to inputs."""
    absolute = destination.absolute()
    resolved = destination.resolve()
    build = (ROOT / "build").resolve()
    if resolved.suffix.lower() != ".json" or not resolved.is_relative_to(build):
        raise ValueError("Report must be a separate JSON file inside this project's ignored build/")
    for path in (absolute, *absolute.parents):
        if path.is_symlink() or (hasattr(path, "is_junction") and path.is_junction()):
            raise ValueError("Report paths must not traverse symbolic links or junctions")
    for path in inputs:
        if resolved == path.resolve() or (resolved.exists() and path.exists() and resolved.samefile(path)):
            raise ValueError("Report aliases an input or dump")
    if resolved.exists() and (not resolved.is_file() or resolved.stat().st_nlink != 1):
        raise ValueError("Report must not replace a linked file or nonregular path")
    resolved.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=resolved.parent,
                                         prefix="collision-oracle-", suffix=".tmp", delete=False) as handle:
            temporary = Path(handle.name)
            handle.write(json.dumps(report, indent=2, allow_nan=False) + "\n")
        os.replace(temporary, resolved)
    finally:
        if temporary is not None:
            temporary.unlink(missing_ok=True)


def authored_fixture(count=3):
    """Tiny synthetic serializer used only by --self-test; no original data."""
    polygon_count = max(1, count)
    node_offset = 48 if count >= 3 else 44
    polygon_offset = node_offset + 32
    position_offset = polygon_offset + polygon_count * 32
    data = bytearray(position_offset + 36)
    struct.pack_into(">4I4f4H", data, 0, len(data), node_offset, polygon_offset, position_offset,
                     -0.0, 0.0, 0.0, 8.0, 0, polygon_count, 3, 1)
    data[40:node_offset] = bytes([0xE1]) * (node_offset - 40)
    if count >= 3:
        struct.pack_into(f">{count}H", data, 40, *range(count))
        word = 40
    else:
        word = (0xF1352468, 0x80008000, 0x80018000)[count]
    struct.pack_into(">8HI2HB7B", data, node_offset, 0, 0, 0, 0, 0, 0, 0, count, word,
                     0, 0, 0, 1, 2, 3, 4, 5, 6, 7)
    for index in range(polygon_count):
        struct.pack_into(">6H3fIH2B", data, polygon_offset + index * 32,
                         0, 1, 2, 0xFFFF, 0xFFFF, 0xFFFF, 0.0, -1.0, 0.0, 0x12345678, 17, 0xAB, 0xCD)
    struct.pack_into(">9f", data, position_offset, -0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0)
    return bytes(data)


def self_test():
    global ROOT
    checks = 0

    def rejected(call):
        nonlocal checks
        try:
            call()
        except (ValueError, KeyError, TypeError, struct.error):
            checks += 1
            return
        raise AssertionError("Malformed authored case was accepted")

    def dump(reference, source):
        result = {key: copy.deepcopy(reference[key]) for key in ("format", "header", "positions", "polygons", "nodes")}
        result["raw_bytes"] = list(source)
        return result

    for count in range(4):
        source = authored_fixture(count)
        reference = parse_reference(source)
        port = dump(reference, source)
        assert not compare(reference, port, source)["errors"]
        assert reference["nodes"][0]["references"] == list(range(count))
        checks += 2
    assert decode_references(b"\x80\x00\xff\xff\x00\x01", 3, 0) == [32768, 65535, 1]
    assert decode_references(b"", 2, 0xFFFFFFFF) == [32767, 32767]
    checks += 2
    source = authored_fixture()
    reference = parse_reference(source)
    mutations = (
        lambda obj: obj["header"].__setitem__("node_offset", 52),
        lambda obj: obj["positions"][0].__setitem__(0, 0.125),
        lambda obj: obj["polygons"][0]["indices"].__setitem__(0, 1),
        lambda obj: obj["polygons"][0]["neighbors"].__setitem__(0, 0),
        lambda obj: obj["polygons"][0]["normal"].__setitem__(1, 1.0),
        lambda obj: obj["polygons"][0].__setitem__("attribute", 0),
        lambda obj: obj["polygons"][0].__setitem__("group", 0),
        lambda obj: obj["polygons"][0]["reserved"].__setitem__(0, 0),
        lambda obj: obj["nodes"][0].__setitem__("grid_z", 1),
        lambda obj: obj["nodes"][0].__setitem__("raw_reference_word", 42),
        lambda obj: obj["nodes"][0]["reserved"].__setitem__(0, 0),
        lambda obj: obj["nodes"][0]["references"].__setitem__(0, 1),
        lambda obj: obj["raw_bytes"].__setitem__(46, 0),
        lambda obj: obj["raw_bytes"].__setitem__(16, 0),
        lambda obj: obj["nodes"][0].__setitem__("number", False),
    )
    for mutation in mutations:
        port = dump(reference, source)
        mutation(port)
        assert compare(reference, port, source)["errors"]
        checks += 1
    port = dump(reference, source)
    port["header"]["root_center"][0] = 0
    port["positions"][0][0] = 0
    result = compare(reference, port, source)
    assert not result["errors"] and result["json_zero_sign_variations"] == 2
    checks += 1
    assert not float32_equal(1.0, struct.unpack(">f", bytes.fromhex("3f800001"))[0])
    checks += 1
    for offset, packed in ((0, struct.pack(">I", len(source) - 1)), (4, struct.pack(">I", 0xFFFFFFFC)),
                           (8, struct.pack(">I", 48)), (32, struct.pack(">H", 16)),
                           (28, struct.pack(">f", 0.0)), (16, bytes.fromhex("7f800000")),
                           (reference["header"]["position_offset"], bytes.fromhex("7fc00000")),
                           (reference["header"]["node_offset"] + 16, struct.pack(">I", len(source) - 2)),
                           (reference["header"]["node_offset"] + 16, struct.pack(">I", 41)),
                           (reference["header"]["node_offset"] + 4, struct.pack(">H", 1)),
                           (reference["header"]["polygon_offset"], struct.pack(">H", 65535)),
                           (40, struct.pack(">H", 32768))):
        malformed = bytearray(source)
        malformed[offset:offset + len(packed)] = packed
        rejected(lambda: parse_reference(bytes(malformed)))
    rejected(lambda: parse_reference(source, reference_budget=2))
    rejected(lambda: parse_reference(source[:39]))
    # Five-node authored tree; every child deliberately aliases the same external
    # list. List sharing and repeated polygon occurrences are legitimate.
    header = reference["header"]
    delta = 4 * NODE_SIZE
    branch_source = bytearray(source[:header["node_offset"]] + bytes(5 * NODE_SIZE) + source[header["polygon_offset"]:])
    struct.pack_into(">4I", branch_source, 0, len(branch_source), header["node_offset"],
                     header["polygon_offset"] + delta, header["position_offset"] + delta)
    struct.pack_into(">H", branch_source, 32, 1)
    struct.pack_into(">H", branch_source, 38, 5)
    for index in range(5):
        struct.pack_into(">8HI2HB7B", branch_source, header["node_offset"] + index * NODE_SIZE,
                         index, 0, 1 if index == 0 else 0, 0, 0, 0, 0, 3, 40,
                         0, 0, int(index != 0), 0, 0, 0, 0, 0, 0, 0)
    branch_reference = parse_reference(bytes(branch_source))
    assert len(branch_reference["nodes"]) == 5
    assert not compare(branch_reference, dump(branch_reference, branch_source), branch_source)["errors"]
    assert aggregate(branch_reference, branch_source)["reference_occurrences"] == 15
    checks += 3
    cyclic = [{"parent": 0, "depth": 0, "first_child": 1}] + [
        {"parent": 0, "depth": 1, "first_child": 0} for _ in range(4)]
    cyclic[1]["first_child"] = 1
    rejected(lambda: validate_tree(cyclic))
    unreachable = [{"parent": 0, "depth": 0, "first_child": 0},
                   {"parent": 0, "depth": 1, "first_child": 0}]
    rejected(lambda: validate_tree(unreachable))
    rejected(lambda: byte_array([False], 1, "test"))
    rejected(lambda: json.loads('{"x":1,"x":2}', object_pairs_hook=unique_object))
    saved_root = ROOT
    with tempfile.TemporaryDirectory(prefix="collision-oracle-authored-") as directory:
        try:
            ROOT = Path(directory)
            build = ROOT / "build"
            build.mkdir()
            input_path, dump_path = build / "authored-input.json", build / "authored-dump.json"
            input_path.write_text("authored input", encoding="utf-8")
            dump_path.write_text("authored dump", encoding="utf-8")
            rejected(lambda: write_report(input_path, {}, [input_path, dump_path]))
            rejected(lambda: write_report(dump_path, {}, [input_path, dump_path]))
            rejected(lambda: write_report(ROOT / "outside-build.json", {}, [input_path]))
            rejected(lambda: write_report(build / "bad.txt", {}, [input_path]))
            linked = build / "linked.json"
            try:
                os.link(input_path, linked)
            except OSError as error:
                print(f"Hardlink creation unavailable in this environment; two authored hardlink checks skipped ({error.__class__.__name__})")
            else:
                rejected(lambda: write_report(linked, {}, [input_path, dump_path]))
                rejected(lambda: write_report(linked, {}, []))
            before = input_path.read_text(encoding="utf-8")
            write_report(build / "report.json", {"authored": True}, [input_path, dump_path])
            write_report(build / "report.json", {"authored": False}, [input_path, dump_path])
            assert input_path.read_text(encoding="utf-8") == before
            assert json.loads((build / "report.json").read_text(encoding="utf-8")) == {"authored": False}
            checks += 2
        finally:
            ROOT = saved_root
    print(f"Collision oracle authored self-test: {checks} checks passed")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path)
    parser.add_argument("--port-dump", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--scan-only", action="store_true", help="Print aggregate source scan; no original arrays")
    parser.add_argument("--self-test", action="store_true", help="Run authored in-memory checks without game files")
    args = parser.parse_args()
    if args.self_test:
        if args.input or args.port_dump or args.report or args.scan_only:
            parser.error("--self-test is a standalone mode")
        self_test()
        return 0
    if args.input is None or (not args.scan_only and (args.port_dump is None or args.report is None)):
        parser.error("Comparison needs --input, --port-dump and --report; source scan needs --input --scan-only")
    if args.scan_only and args.port_dump is not None:
        parser.error("--scan-only cannot consume --port-dump")
    if args.input.stat().st_size > MAX_BYTES:
        raise ValueError("Original input exceeds oracle byte budget")
    source = args.input.read_bytes()
    reference = parse_reference(source)
    report = {"schema_version": 1, "check": "Independent authored BE collision serialization; no original collision behavior",
              "corroborating_upstream_commit": UPSTREAM_COMMIT, "input_name": args.input.name,
              **aggregate(reference, source)}
    inputs = [args.input]
    if not args.scan_only:
        if args.port_dump.stat().st_size > MAX_DUMP_BYTES:
            raise ValueError("Port dump exceeds oracle byte budget")
        dump_bytes = args.port_dump.read_bytes()
        port = json.loads(dump_bytes.decode("utf-8-sig"), object_pairs_hook=unique_object, parse_constant=invalid_constant)
        result = compare(reference, port, source)
        report.update(dump_sha256=sha256(dump_bytes), passed=not result["errors"], **result)
        inputs.append(args.port_dump)
    if args.report is not None:
        write_report(args.report, report, inputs)
    if args.scan_only:
        print(json.dumps(report, indent=2, allow_nan=False))
    else:
        print(f"Independent collision comparison: {args.input.name}, {len(reference['positions'])} positions, "
              f"{len(reference['polygons'])} polygons, {len(reference['nodes'])} nodes, "
              f"{len(report['errors'])} discrepancies, {report['differing_raw_bytes']} raw-byte differences")
    return 0 if args.scan_only or report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
