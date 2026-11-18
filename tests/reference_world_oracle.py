"""Independent authored Python reader for the first portable RWWorld subset.

Uses public RenderWareFile layout corroboration, not the port's parser or
another engine execution. Full original arrays remain in ignored local dumps.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct

from reference_model_oracle import children, compare, exactly_one, material_list, material_signature

ROOT = Path(__file__).resolve().parents[1]
RWFILE_COMMIT = "7df8dee1a27ede0cf9164245214d7c9c3afbf99a"


def same_float32(first, second):
    # JSON may write negative zero as the integer -0; its sign is immaterial.
    return len(first) == len(second) and all(
        (a == 0 and b == 0) or struct.pack("<f", a) == struct.pack("<f", b)
        for a, b in zip(first, second))


def oriented(indices):
    a, b, c = indices
    return min((a, b, c), (b, c, a), (c, a, b))


def parse_reference(path: Path):
    if path.stat().st_size > 64 * 1024 * 1024:
        raise ValueError("World exceeds independent reference budget")
    data = path.read_bytes()
    top = list(children(data, 0, len(data)))
    if len(top) != 1 or top[0].kind != 11:
        raise ValueError("Expected one RenderWare world")
    parts = list(children(data, top[0].begin, top[0].end))
    header = exactly_one(parts, 1)
    if header.end - header.begin != 64:
        raise ValueError("Oracle supports the selected 64-byte world header")
    offset = header.begin
    root_kind = struct.unpack_from("<I", data, offset)[0]
    inverse_origin = list(struct.unpack_from("<3f", data, offset + 4))
    triangle_count, vertex_count, plane_count, leaf_count, collision_bytes, flags = struct.unpack_from("<6I", data, offset + 16)
    bounds_max = list(struct.unpack_from("<3f", data, offset + 40))
    bounds_min = list(struct.unpack_from("<3f", data, offset + 52))
    if flags & 0x0F000000:
        raise ValueError("Native world geometry is outside the portable oracle")
    if collision_bytes or triangle_count > 20000 or vertex_count > 40000 or plane_count > 1024 or leaf_count > 1024:
        raise ValueError("World exceeds the supported portable-reference subset")
    uv_sets = (flags >> 16) & 255
    if uv_sets == 0:
        uv_sets = 1 if flags & 4 else 2 if flags & 0x80 else 0
    if uv_sets > 1:
        raise ValueError("Oracle supports one world UV set")
    materials = material_list(data, exactly_one(parts, 8))
    sector_roots = [part for part in parts if part.kind in (9, 10)]
    if len(sector_roots) != 1 or root_kind not in (0, 1) or sector_roots[0].kind != (9 if root_kind else 10):
        raise ValueError("World root type disagrees with its structure")
    vertices, triangles, sectors = [], [], []
    observed_planes = 0

    def sector(part, depth=0):
        nonlocal observed_planes
        if depth > 256:
            raise ValueError("Reference sector recursion budget exceeded")
        inner = list(children(data, part.begin, part.end))
        structure = exactly_one(inner, 1)
        if part.kind == 10:
            if structure.end - structure.begin != 24:
                raise ValueError("Unexpected plane sector structure")
            axis, _, left_kind, right_kind, _, _ = struct.unpack_from("<IfIIff", data, structure.begin)
            branches = [child for child in inner if child.kind in (9, 10)]
            if axis not in (0, 4, 8) or left_kind not in (0, 1) or right_kind not in (0, 1) or len(branches) != 2:
                raise ValueError("Invalid plane branches")
            if branches[0].kind != (9 if left_kind else 10) or branches[1].kind != (9 if right_kind else 10):
                raise ValueError("Typed plane child flags disagree")
            observed_planes += 1
            sector(branches[0], depth + 1)
            sector(branches[1], depth + 1)
            return
        if structure.end - structure.begin < 44:
            raise ValueError("Incomplete leaf sector")
        window, count_tri, count_vert = struct.unpack_from("<3I", data, structure.begin)
        leaf_max = list(struct.unpack_from("<3f", data, structure.begin + 12))
        leaf_min = list(struct.unpack_from("<3f", data, structure.begin + 24))
        expected_bytes = 44 + count_vert * (12 + (4 if flags & 16 else 0) + (4 if flags & 8 else 0) + uv_sets * 8) + count_tri * 8
        if expected_bytes != structure.end - structure.begin or count_vert > vertex_count or count_tri > triangle_count:
            raise ValueError("Leaf arrays do not fill the declared structure")
        cursor = structure.begin + 44
        positions = [list(struct.unpack_from("<3f", data, cursor + index * 12)) for index in range(count_vert)]
        cursor += count_vert * 12 + (count_vert * 4 if flags & 16 else 0)
        colors = [[1.0] * 4 for _ in range(count_vert)]
        if flags & 8:
            colors = [[value / 255.0 for value in struct.unpack_from("<4B", data, cursor + index * 4)] for index in range(count_vert)]
            cursor += count_vert * 4
        uv = [list(struct.unpack_from("<2f", data, cursor + index * 8)) for index in range(count_vert)] if uv_sets else [[0.0, 0.0] for _ in range(count_vert)]
        cursor += count_vert * uv_sets * 8
        base = len(vertices)
        vertices.extend(position + coordinates + color for position, coordinates, color in zip(positions, uv, colors))
        for index in range(count_tri):
            material, a, b, c = struct.unpack_from("<4H", data, cursor + index * 8)
            if max(a, b, c) >= count_vert or material + window >= len(materials):
                raise ValueError("Leaf triangle or material-window reference is invalid")
            triangles.append((a + base, b + base, c + base, material + window))
        sectors.append({"first_vertex": base, "vertex_count": count_vert, "triangle_count": count_tri,
                        "material_window_base": window, "bounds_min": leaf_min, "bounds_max": leaf_max})

    sector(sector_roots[0])
    if len(vertices) != vertex_count or len(triangles) != triangle_count or observed_planes != plane_count or len(sectors) != leaf_count:
        raise ValueError("Observed geometry/sector counts disagree with world header")
    if not vertices or not triangles:
        raise ValueError("World contains no portable triangles")
    model = {"frame_count": 0, "geometry_count": 0, "atomic_count": 0, "vertices": vertices,
             "triangles": triangles, "materials": materials,
             "bounds_min": [min(vertex[axis] for vertex in vertices) for axis in range(3)],
             "bounds_max": [max(vertex[axis] for vertex in vertices) for axis in range(3)]}
    metadata = {"flags": flags, "plane_count": plane_count, "sector_count": leaf_count,
                "inverse_origin": inverse_origin, "declared_bounds_min": bounds_min,
                "declared_bounds_max": bounds_max,
                "nonempty_sectors": sum(part["vertex_count"] != 0 for part in sectors),
                "nonzero_material_windows": sum(part["material_window_base"] != 0 for part in sectors)}
    return model, metadata


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--port-dump", type=Path, required=True)
    parser.add_argument("--port-report", type=Path)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    destination = args.report.resolve()
    if not destination.is_relative_to((ROOT / "build").resolve()) or destination.suffix.lower() != ".json":
        raise ValueError("Reference report must be a JSON file in ignored build/")
    sources = [args.input, args.port_dump] + ([args.port_report] if args.port_report else [])
    if destination in [path.resolve() for path in sources] or (destination.exists() and destination.stat().st_nlink > 1):
        raise ValueError("Reference report must not overwrite source or linked files")
    reference, metadata = parse_reference(args.input)
    port = json.loads(args.port_dump.read_text(encoding="utf-8-sig"))
    errors, compared, unmatched = compare(reference, port)
    if len(reference["vertices"]) != len(port["vertices"]) or any(
            not same_float32(a, b) for a, b in zip(reference["vertices"], port["vertices"])):
        errors.append("World position/UV/prelight values differ after float32 round-trip")
    expected_topology = Counter((material_signature(reference["materials"][material]), oriented((a, b, c)))
                                for a, b, c, material in reference["triangles"])
    actual_topology = Counter()
    for mesh in port["meshes"]:
        signature = material_signature(port["materials"][mesh["material_index"]])
        for index in range(mesh["first_index"], mesh["first_index"] + mesh["index_count"], 3):
            actual_topology[(signature, oriented(port["indices"][index:index + 3]))] += 1
    if actual_topology != expected_topology:
        errors.append("World oriented vertex indices/material assignments differ")
    if args.port_report:
        summary = json.loads(args.port_report.read_text(encoding="utf-8-sig"))
        for name in ("flags", "plane_count", "sector_count"):
            if summary[name] != metadata[name]:
                errors.append(f"World {name} differs")
        for name in ("inverse_origin", "declared_bounds_min", "declared_bounds_max"):
            if not same_float32(summary[name], metadata[name]):
                errors.append(f"World {name} differs")
    result = {"schema_version": 1, "check": "Independent authored Python portable-world parser; no native GX or console scene parity",
              "corroborating_renderwarefile_commit": RWFILE_COMMIT, "passed": not errors,
              "input_name": args.input.name, "input_sha256": hashlib.sha256(args.input.read_bytes()).hexdigest(),
              "dump_sha256": hashlib.sha256(args.port_dump.read_bytes()).hexdigest(), "world": metadata,
              "vertex_count": len(reference["vertices"]), "compared_triangles": compared,
              "unmatched_triangles": unmatched, "material_count": len(reference["materials"]), "errors": errors}
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Independent world comparison: {compared} triangles, {len(errors)} discrepancies")
    return 0 if not errors else 1


if __name__ == "__main__":
    raise SystemExit(main())
