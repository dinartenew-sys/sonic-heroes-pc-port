"""Independent standard DFF parser for checking local static-model dumps.

This is an authored Python parser corroborated with pinned public librw source,
not an execution of librw's original loader or a console rendering comparison.
"""
from __future__ import annotations

import argparse
from collections import Counter, defaultdict
from dataclasses import dataclass
import hashlib
import json
import math
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
LIBRW_COMMIT = "18532c2e13efbc1aa43f0b00b4459831f9414de0"


@dataclass(frozen=True)
class Chunk:
    kind: int
    begin: int
    end: int
    version: int


def children(data: bytes, begin: int, end: int):
    while begin < end:
        if end - begin < 12:
            raise ValueError("Truncated chunk header")
        kind, length, library = struct.unpack_from("<III", data, begin)
        payload = begin + 12
        following = payload + length
        if following > end:
            raise ValueError("Chunk crosses its enclosing boundary")
        version = (((library >> 14) & 0x3FF00) + 0x30000) | ((library >> 16) & 0x3F) if library & 0xFFFF0000 else library << 8
        yield Chunk(kind, payload, following, version)
        begin = following


def exactly_one(parts, kind: int) -> Chunk:
    selected = [part for part in parts if part.kind == kind]
    if len(selected) != 1:
        raise ValueError(f"Expected one chunk of type {kind}")
    return selected[0]


def read_string(data: bytes, part: Chunk) -> str:
    return data[part.begin:part.end].split(b"\0", 1)[0].decode("ascii")


def material(data: bytes, part: Chunk):
    parts = list(children(data, part.begin, part.end))
    fields = exactly_one(parts, 1)
    if fields.end - fields.begin < 16:
        raise ValueError("Short material structure")
    textured = struct.unpack_from("<I", data, fields.begin + 12)[0]
    result = {"color": list(data[fields.begin + 4:fields.begin + 8]),
              "texture_name": "", "mask_name": "", "filter_addressing": 0}
    if textured:
        texture = exactly_one(parts, 6)
        texture_parts = list(children(data, texture.begin, texture.end))
        texture_struct = exactly_one(texture_parts, 1)
        if texture_struct.end - texture_struct.begin != 4:
            raise ValueError("Unexpected texture reference structure")
        result["filter_addressing"] = struct.unpack_from("<I", data, texture_struct.begin)[0]
        strings = [item for item in texture_parts if item.kind == 2]
        if len(strings) != 2:
            raise ValueError("Expected texture name and mask")
        result["texture_name"] = read_string(data, strings[0])
        result["mask_name"] = read_string(data, strings[1])
    return result


def material_list(data: bytes, part: Chunk):
    parts = list(children(data, part.begin, part.end))
    fields = exactly_one(parts, 1)
    count = struct.unpack_from("<I", data, fields.begin)[0]
    if count > 4096 or fields.end - fields.begin != 4 + count * 4:
        raise ValueError("Invalid material list")
    references = struct.unpack_from(f"<{count}i", data, fields.begin + 4)
    material_chunks = iter(item for item in parts if item.kind == 7)
    results = []
    for reference in references:
        if reference == -1:
            results.append(material(data, next(material_chunks)))
        elif 0 <= reference < len(results):
            results.append(results[reference])
        else:
            raise ValueError("Invalid shared material reference")
    if next(material_chunks, None) is not None:
        raise ValueError("Unexpected extra material")
    return results


def geometry(data: bytes, part: Chunk):
    parts = list(children(data, part.begin, part.end))
    fields = exactly_one(parts, 1)
    if fields.end - fields.begin < 40:
        raise ValueError("Short geometry structure")
    flags, triangle_count, vertex_count, morph_count = struct.unpack_from("<4I", data, fields.begin)
    if flags & 0x01000000 or morph_count != 1:
        raise ValueError("Oracle supports only standard single-morph geometry")
    if triangle_count > 5000 or vertex_count > 20000:
        raise ValueError("Static prop exceeds independent-comparison budget")
    cursor = fields.begin + 16 + (12 if fields.version < 0x34000 else 0)
    colors = [[1.0] * 4 for _ in range(vertex_count)]
    if flags & 8:
        colors = [[value / 255.0 for value in struct.unpack_from("<4B", data, cursor + index * 4)] for index in range(vertex_count)]
        cursor += vertex_count * 4
    texture_sets = (flags >> 16) & 0xFF
    if texture_sets == 0:
        texture_sets = 1 if flags & 4 else 2 if flags & 0x80 else 0
    if texture_sets > 8:
        raise ValueError("Unsupported texture-coordinate set count")
    uv = [list(struct.unpack_from("<2f", data, cursor + index * 8)) for index in range(vertex_count)] if texture_sets else [[0.0, 0.0] for _ in range(vertex_count)]
    cursor += vertex_count * 8 * texture_sets
    triangles = []
    for index in range(triangle_count):
        b, a, mat, c = struct.unpack_from("<4H", data, cursor + index * 8)
        if max(a, b, c) >= vertex_count:
            raise ValueError("Triangle index outside geometry")
        triangles.append((a, b, c, mat))
    cursor += triangle_count * 8
    sphere_and_flags = struct.unpack_from("<4f2I", data, cursor)
    cursor += 24
    if not sphere_and_flags[4]:
        raise ValueError("Geometry has no base positions")
    positions = [list(struct.unpack_from("<3f", data, cursor + index * 12)) for index in range(vertex_count)]
    cursor += vertex_count * 12
    if sphere_and_flags[5]:
        cursor += vertex_count * 12
    if cursor != fields.end:
        raise ValueError("Geometry fields do not fill their declared structure")
    materials = material_list(data, exactly_one(parts, 8))
    if any(triangle[3] >= len(materials) for triangle in triangles):
        raise ValueError("Triangle material outside material list")
    return {"positions": positions, "uv": uv, "colors": colors, "triangles": triangles, "materials": materials}


def multiply(first, second):
    return [[sum(first[row][k] * second[k][column] for k in range(4)) for column in range(4)] for row in range(4)]


def parse_reference(path: Path):
    if path.stat().st_size > 32 * 1024 * 1024:
        raise ValueError("Independent static-model oracle input budget exceeded")
    data = path.read_bytes()
    root = exactly_one(list(children(data, 0, len(data))), 16)
    parts = list(children(data, root.begin, root.end))
    clump = exactly_one(parts, 1)
    atomic_count = struct.unpack_from("<I", data, clump.begin)[0]
    frame_list = exactly_one(parts, 14)
    frame_structure = exactly_one(list(children(data, frame_list.begin, frame_list.end)), 1)
    frame_count = struct.unpack_from("<I", data, frame_structure.begin)[0]
    if frame_count > 10000 or frame_structure.end - frame_structure.begin != 4 + frame_count * 56:
        raise ValueError("Invalid frame structure")
    worlds = []
    for index in range(frame_count):
        offset = frame_structure.begin + 4 + index * 56
        values = struct.unpack_from("<12f", data, offset)
        parent = struct.unpack_from("<i", data, offset + 48)[0]
        local = [list(values[row * 3:row * 3 + 3]) + [0.0] for row in range(4)]
        local[3][3] = 1.0
        if parent < -1 or parent >= index:
            raise ValueError("Oracle requires ordered acyclic frame parents")
        worlds.append(local if parent == -1 else multiply(local, worlds[parent]))
    geometry_list = exactly_one(parts, 26)
    geometry_parts = list(children(data, geometry_list.begin, geometry_list.end))
    geometry_count = struct.unpack_from("<I", data, exactly_one(geometry_parts, 1).begin)[0]
    geometries = [geometry(data, part) for part in geometry_parts if part.kind == 15]
    if geometry_count != len(geometries):
        raise ValueError("Geometry list count disagrees with entries")
    atomics = [part for part in parts if part.kind == 20]
    if len(atomics) != atomic_count:
        raise ValueError("Atomic count disagrees with entries")
    vertices, triangles, materials = [], [], []
    for atomic in atomics:
        structure = exactly_one(list(children(data, atomic.begin, atomic.end)), 1)
        frame, geo, flags, _ = struct.unpack_from("<4I", data, structure.begin)
        if frame >= len(worlds) or geo >= len(geometries):
            raise ValueError("Atomic references absent frame or geometry")
        if not flags & 4:
            continue
        world, source = worlds[frame], geometries[geo]
        vertex_base, material_base = len(vertices), len(materials)
        for position, uv, color in zip(source["positions"], source["uv"], source["colors"]):
            point = position + [1.0]
            transformed = [sum(point[k] * world[k][column] for k in range(4)) for column in range(3)]
            vertices.append(transformed + uv + color)
        materials.extend(source["materials"])
        triangles.extend((a + vertex_base, b + vertex_base, c + vertex_base, mat + material_base) for a, b, c, mat in source["triangles"])
    if not vertices or len(triangles) > 5000:
        raise ValueError("Static model is empty or exceeds the comparison budget")
    return {"frame_count": frame_count, "geometry_count": geometry_count, "atomic_count": atomic_count,
            "vertices": vertices, "triangles": triangles, "materials": materials,
            "bounds_min": [min(vertex[axis] for vertex in vertices) for axis in range(3)],
            "bounds_max": [max(vertex[axis] for vertex in vertices) for axis in range(3)]}


def material_signature(material):
    return (tuple(material["color"]), material["texture_name"], material["mask_name"], material["filter_addressing"])


def close(first, second):
    return len(first) == len(second) and all(math.isfinite(a) and math.isfinite(b) and math.isclose(a, b, rel_tol=1e-6, abs_tol=1e-5) for a, b in zip(first, second))


def compare(reference, port):
    errors = []
    for name in ("frame_count", "geometry_count", "atomic_count"):
        if reference[name] != port[name]:
            errors.append(f"{name} differs")
    for name in ("bounds_min", "bounds_max"):
        if not close(reference[name], port[name]):
            errors.append(f"{name} differs")
    expected_vertices, actual_vertices = reference["vertices"], port["vertices"]
    if len(expected_vertices) != len(actual_vertices) or any(not close(a, b) for a, b in zip(expected_vertices, actual_vertices)):
        errors.append("Flattened positions/UVs/prelight RGBA differ")
    if Counter(map(material_signature, reference["materials"])) != Counter(map(material_signature, port["materials"])):
        errors.append("Material colors, texture/mask names or sampler flags differ")
    expected = defaultdict(list)
    for a, b, c, material in reference["triangles"]:
        expected[material_signature(reference["materials"][material])].append([expected_vertices[a], expected_vertices[b], expected_vertices[c]])
    compared = unmatched = 0
    indices = port["indices"]
    if any(not isinstance(index, int) or index < 0 or index >= len(actual_vertices) for index in indices):
        raise ValueError("Port triangle refers to an absent vertex")
    for mesh in port["meshes"]:
        begin, count = mesh["first_index"], mesh["index_count"]
        if begin < 0 or count < 0 or count % 3 or begin + count > len(indices):
            raise ValueError("Port mesh indices are invalid")
        if mesh["material_index"] < 0 or mesh["material_index"] >= len(port["materials"]):
            raise ValueError("Port mesh refers to an absent material")
        candidates = expected[material_signature(port["materials"][mesh["material_index"]])]
        for offset in range(begin, begin + count, 3):
            triangle = [actual_vertices[indices[offset + corner]] for corner in range(3)]
            match = next((index for index, candidate in enumerate(candidates) if any(
                all(close(triangle[corner], candidate[(corner + rotation) % 3]) for corner in range(3)) for rotation in range(3))), None)
            compared += 1
            if match is None:
                unmatched += 1
            else:
                candidates.pop(match)
    remaining = sum(map(len, expected.values()))
    if unmatched or remaining or compared != len(reference["triangles"]):
        errors.append("Oriented triangle corners/material assignments differ")
    return errors, compared, unmatched + remaining


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--port-dump", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    destination = args.report.resolve()
    if not destination.is_relative_to((ROOT / "build").resolve()) or destination.suffix.lower() != ".json":
        raise ValueError("Report must remain a JSON file in ignored build/")
    if destination in (args.input.resolve(), args.port_dump.resolve()) or (destination.exists() and destination.stat().st_nlink > 1):
        raise ValueError("Report must not overwrite inputs or linked files")
    reference = parse_reference(args.input)
    port = json.loads(args.port_dump.read_text(encoding="utf-8-sig"))
    errors, triangles, unmatched = compare(reference, port)
    result = {"schema_version": 1, "check": "Independent authored Python standard-DFF parser; no console rendering parity",
              "corroborating_librw_commit": LIBRW_COMMIT, "passed": not errors,
              "input_name": args.input.name, "input_sha256": hashlib.sha256(args.input.read_bytes()).hexdigest(),
              "dump_sha256": hashlib.sha256(args.port_dump.read_bytes()).hexdigest(),
              "frame_count": reference["frame_count"], "geometry_count": reference["geometry_count"],
              "atomic_count": reference["atomic_count"], "vertex_count": len(reference["vertices"]),
              "compared_triangles": triangles, "unmatched_triangles": unmatched,
              "material_count": len(reference["materials"]), "errors": errors}
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Independent DFF comparison: {args.input.name}, {triangles} triangles, {len(errors)} discrepancies")
    return 0 if not errors else 1


if __name__ == "__main__":
    raise SystemExit(main())
