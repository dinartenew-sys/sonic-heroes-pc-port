"""Independent authored big-endian SET reader and local-dump comparison.

Corroborated by the pinned public HeroesPowerPlant layout reader, not an
execution of that editor or of the port's C++ parser. No game data is embedded.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
HPP_COMMIT = "f5ac4e418a142b41d81b6f28f87dc97c37ba2954"
SLOT_COUNT, SLOT_SIZE = 2048, 0x30
MISC_OFFSET, MISC_SIZE = 0x18000, 0x24
MAX_BYTES, MAX_MISC = 4 * 1024 * 1024, 65536


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def float32_equal(first, second) -> bool:
    """Exact binary32 value agreement; JSON integer -0 may lose zero's sign."""
    if isinstance(first, bool) or isinstance(second, bool):
        return False
    try:
        if not math.isfinite(first) or not math.isfinite(second):
            return False
        if first == 0 and second == 0:
            return True
        return struct.pack(">f", first) == struct.pack(">f", second)
    except (TypeError, ValueError, OverflowError, struct.error):
        return False


def byte_array(value, length: int, label: str) -> bytes:
    if not isinstance(value, list) or len(value) != length or any(
            type(item) is not int or item < 0 or item > 255 for item in value):
        raise ValueError(f"Invalid {label} byte array")
    return bytes(value)


def parse_reference(data: bytes):
    if len(data) < MISC_OFFSET or len(data) > MAX_BYTES:
        raise ValueError("SET input is outside the complete-table byte budget")
    if (len(data) - MISC_OFFSET) % MISC_SIZE:
        raise ValueError("SET input has an incomplete misc record")
    misc_count = (len(data) - MISC_OFFSET) // MISC_SIZE
    if misc_count > MAX_MISC:
        raise ValueError("SET misc record budget exceeded")
    raw_slots = [data[index * SLOT_SIZE:(index + 1) * SLOT_SIZE]
                 for index in range(SLOT_COUNT)]
    misc_records = [data[MISC_OFFSET + index * MISC_SIZE:MISC_OFFSET + (index + 1) * MISC_SIZE]
                    for index in range(misc_count)]
    objects = []
    for slot_index, record in enumerate(raw_slots):
        object_id = int.from_bytes(record[0x28:0x2A], "big")
        if object_id == 0:
            continue
        values = struct.unpack_from(">3f3i", record)
        position, rotation = list(values[:3]), list(values[3:])
        if not all(math.isfinite(value) for value in position):
            raise ValueError("Active SET position is not finite")
        misc_index = int.from_bytes(record[0x2C:0x30], "big")
        if misc_index and misc_index >= misc_count:
            raise ValueError("Active SET misc index is outside the complete tail")
        objects.append({
            "slot_index": slot_index, "position": position, "rotation": rotation,
            "raw_groups": [list(record[begin:begin + 4]) for begin in range(0x18, 0x28, 4)],
            "list": record[0x28], "type": record[0x29],
            "communication_id": record[0x2A], "range": record[0x2B],
            "object_id": object_id, "misc_index": misc_index,
            "misc_payload_offset": MISC_OFFSET + misc_index * MISC_SIZE + 4 if misc_index else 0,
        })
    return {"input_bytes": len(data), "raw_slots": raw_slots,
            "misc_records": misc_records, "objects": objects}


def active_record(port, original: bytes) -> tuple[bytes, int]:
    """Re-encode semantic fields; preserve only an immaterial zero sign from raw."""
    position, rotation = port["position"], port["rotation"]
    if not isinstance(position, list) or len(position) != 3 or not all(
            float32_equal(value, value) for value in position):
        raise ValueError("Invalid active position")
    if not isinstance(rotation, list) or len(rotation) != 3 or any(
            type(value) is not int or not -(1 << 31) <= value < (1 << 31) for value in rotation):
        raise ValueError("Invalid active signed rotation")
    groups = port["raw_groups"]
    if not isinstance(groups, list) or len(groups) != 4:
        raise ValueError("Active record must retain four raw groups")
    fields = [port[name] for name in ("list", "type", "communication_id", "range")]
    if any(type(value) is not int or not 0 <= value <= 255 for value in fields):
        raise ValueError("Invalid active byte fields")
    index = port["misc_index"]
    if type(index) is not int or not 0 <= index < (1 << 32):
        raise ValueError("Invalid active misc index")
    result = bytearray(struct.pack(">3f3i", *position, *rotation))
    for group in groups:
        result.extend(byte_array(group, 4, "raw group"))
    result.extend(fields)
    result.extend(struct.pack(">I", index))
    sign_changes = 0
    for axis in range(3):
        offset = axis * 4
        original_value = struct.unpack_from(">f", original, offset)[0]
        if position[axis] == 0 and original_value == 0 and result[offset:offset + 4] != original[offset:offset + 4]:
            result[offset:offset + 4] = original[offset:offset + 4]
            sign_changes += 1
    return bytes(result), sign_changes


def compare(reference, port, source: bytes):
    errors = []
    if port["input_bytes"] != reference["input_bytes"]:
        errors.append("Input byte count differs")
    raw_slots = port["raw_slots"]
    if not isinstance(raw_slots, list) or len(raw_slots) != SLOT_COUNT:
        raise ValueError("Dump must contain all 2048 raw slots")
    misc = port["misc_records"]
    if not isinstance(misc, list) or len(misc) != len(reference["misc_records"]):
        raise ValueError("Dump must contain every raw misc record")
    reconstructed = b"".join(byte_array(slot, SLOT_SIZE, "raw slot") for slot in raw_slots)
    reconstructed += b"".join(byte_array(record["header"], 4, "misc header") +
                               byte_array(record["bytes"], 32, "misc payload") for record in misc)
    differing_raw = sum(first != second for first, second in zip(source, reconstructed)) + abs(len(source) - len(reconstructed))
    if differing_raw:
        errors.append("Raw slot/misc byte round-trip differs")
    expected_objects, actual_objects = reference["objects"], port["objects"]
    if not isinstance(actual_objects, list) or len(expected_objects) != len(actual_objects):
        raise ValueError("Active-object count differs")
    scalar_fields = ("slot_index", "list", "type", "communication_id", "range", "object_id", "misc_index", "misc_payload_offset")
    differing_objects = semantic_bytes = zero_sign_changes = 0
    for expected, actual in zip(expected_objects, actual_objects):
        fields_differ = any(type(actual[field]) is not int or actual[field] != expected[field] for field in scalar_fields)
        fields_differ |= not isinstance(actual["position"], list) or len(actual["position"]) != 3 or any(
            not float32_equal(first, second) for first, second in zip(expected["position"], actual["position"]))
        fields_differ |= actual["rotation"] != expected["rotation"] or actual["raw_groups"] != expected["raw_groups"]
        original = reference["raw_slots"][expected["slot_index"]]
        encoded, sign_changes = active_record(actual, original)
        different = sum(first != second for first, second in zip(original, encoded))
        semantic_bytes += different
        zero_sign_changes += sign_changes
        differing_objects += bool(fields_differ or different)
    if differing_objects:
        errors.append("Active semantic fields, sparse slot order or semantic byte round-trip differ")
    return {"errors": errors, "differing_objects": differing_objects,
            "differing_raw_bytes": differing_raw, "differing_active_semantic_bytes": semantic_bytes,
            "json_zero_sign_variations": zero_sign_changes,
            "raw_roundtrip_sha256": sha256(reconstructed)}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--port-dump", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    destination = args.report.resolve()
    if not destination.is_relative_to((ROOT / "build").resolve()) or destination.suffix.lower() != ".json":
        raise ValueError("Comparison report must be JSON inside ignored build/")
    if destination in (args.input.resolve(), args.port_dump.resolve()) or (destination.exists() and destination.stat().st_nlink > 1):
        raise ValueError("Comparison report must not overwrite an input or linked file")
    if args.input.stat().st_size > MAX_BYTES or args.port_dump.stat().st_size > 32 * 1024 * 1024:
        raise ValueError("Input/dump exceeds oracle budgets")
    source = args.input.read_bytes()
    reference = parse_reference(source)
    port = json.loads(args.port_dump.read_text(encoding="utf-8-sig"))
    comparison = compare(reference, port, source)
    objects = reference["objects"]
    result = {"schema_version": 1,
              "check": "Independent authored big-endian SET parser and complete raw-byte round-trip; no object behavior",
              "corroborating_hpp_commit": HPP_COMMIT, "passed": not comparison["errors"],
              "input_name": args.input.name, "input_sha256": sha256(source),
              "dump_sha256": sha256(args.port_dump.read_bytes()), "input_bytes": len(source),
              "slot_count": SLOT_COUNT, "active_object_count": len(objects),
              "first_active_slot": objects[0]["slot_index"] if objects else None,
              "last_active_slot": objects[-1]["slot_index"] if objects else None,
              "misc_record_count": len(reference["misc_records"]),
              "referenced_misc_count": len({record["misc_index"] for record in objects if record["misc_index"]}),
              **comparison}
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Independent SET comparison: {args.input.name}, {len(objects)} active slots, "
          f"{comparison['differing_objects']} field differences, {comparison['differing_raw_bytes']} raw-byte differences")
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
