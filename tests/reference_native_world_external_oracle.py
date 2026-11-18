"""Execute unchanged pinned RenderWareFile native decoding on a strict gate.

Original native bytes and decoded face streams stay in subprocess memory. This
adapter is not an independent test of the RW container or material parser.
"""
from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import subprocess

COMMIT = "7df8dee1a27ede0cf9164245214d7c9c3afbf99a"
SOURCES = {
    "NativeDataGC.cs": "7115e57919ae227fc2671a9d0b14f28a114c7e46da9bd9a01a82f167e12744f3",
    "Shared.cs": "debf7917ef05dac8bb293d35a733843afc2d1fef2ac4f5dbf613a683b9c59e82",
    "Color.cs": "94aa5c6e848184ee0819c5d911e4e894c6676c9fb09e95f2b9b53a318e92869e",
    "Vertex2.cs": "7ea6d640e5c389b7a3ec67d9be7bb084fadfd8b6159da3fce40462d443193706",
    "Vertex3.cs": "e9abdc8ed3968f50ecf654dee5700ec9fd1132f1fc503d370925abeecfe2a09a",
}


def u32(data, at):
    return struct.unpack_from("<I", data, at)[0]


def chunks(data, begin, end):
    count = 0
    while begin != end:
        if end - begin < 12:
            raise ValueError("Incomplete RW chunk header")
        kind, length, _ = struct.unpack_from("<3I", data, begin)
        body, finish = begin + 12, begin + 12 + length
        if finish > end or count >= 65536:
            raise ValueError("RW chunk bounds/count exceeded")
        yield kind, body, finish
        begin = finish
        count += 1


def one(parts, kind):
    matches = [part for part in parts if part[0] == kind]
    if len(matches) != 1:
        raise ValueError(f"Expected exactly one RW chunk {kind}")
    return matches[0]


def gate_native(native, mesh_count):
    """Bounds preflight only; attribute values are decoded by original C#."""
    if len(native) < 24 or u32(native, 0) != 6:
        raise ValueError("Expected bounded GameCube native struct")
    header_size, data_size = struct.unpack_from("<2I", native, 4)
    if 12 + header_size + data_size != len(native):
        raise ValueError("Native lengths do not fill struct")
    count = struct.unpack_from(">I", native, 20)[0]
    if count != 3 or header_size != 12 + count * 8 + mesh_count * 8:
        raise ValueError("Oracle requires canonical three-attribute header")
    descriptors = []
    for index, (semantic, width) in enumerate(((9, 12), (11, 4), (13, 8))):
        offset, attr, stride, index_type, unknown = struct.unpack_from(">IBBBB", native, 24 + index * 8)
        if attr != semantic or stride != width or index_type not in (2, 3) or unknown != 0:
            raise ValueError("Oracle requires tight POS/CLR0/TEX0 descriptors")
        if offset >= data_size or (descriptors and offset <= descriptors[-1][0]):
            raise ValueError("Oracle requires strictly increasing array starts")
        descriptors.append((offset, width, index_type - 1))
    blob = memoryview(native)[12 + header_size:]
    ranges = [struct.unpack_from(">2I", native, 24 + count * 8 + i * 8) for i in range(mesh_count)]
    previous_end = 0
    for offset, length in sorted(ranges):
        if not length or offset < previous_end or offset + length > descriptors[0][0]:
            raise ValueError("Oracle requires disjoint lists before attribute arrays")
        previous_end = offset + length
    primitives = corners = 0
    for offset, length in ranges:
        at, end = offset, offset + length
        while at != end:
            opcode = blob[at]
            at += 1
            if opcode == 0:
                continue
            if opcode != 0x98 or end - at < 2:
                raise ValueError("Oracle accepts only complete VAT-0 strips")
            vertices = struct.unpack_from(">H", blob, at)[0]
            at += 2
            if not 3 <= vertices <= 255:
                raise ValueError("Original reader uses only low count byte")
            if vertices * sum(desc[2] for desc in descriptors) > end - at:
                raise ValueError("Indices exceed list window")
            for _ in range(vertices):
                for index, (start, width, index_width) in enumerate(descriptors):
                    value = blob[at] if index_width == 1 else struct.unpack_from(">H", blob, at)[0]
                    at += index_width
                    array_end = descriptors[index + 1][0] if index + 1 < len(descriptors) else data_size
                    if value >= 32768 or start + (value + 1) * width > array_end:
                        raise ValueError("Index exceeds original signed-index or array limits")
            primitives += 1
            corners += vertices
            if primitives > 1000000 or corners > 2000000:
                raise ValueError("Oracle command/corner work budget exceeded")
    return {"primitives": primitives, "corners": corners}


def envelope(path):
    if path.stat().st_size > 64 * 1024 * 1024:
        raise ValueError("Oracle source exceeds 64 MiB")
    data = path.read_bytes()
    top = list(chunks(data, 0, len(data)))
    if len(top) != 1 or top[0][0] != 11:
        raise ValueError("Expected one RW world")
    parts = list(chunks(data, top[0][1], top[0][2]))
    _, start, end = one(parts, 1)
    if end - start != 64:
        raise ValueError("Oracle requires 64-byte world metadata")
    flags = u32(data, start + 36)
    if (flags & 0x0f000000) != 0x01000000 or (flags & 0x10) or not (flags & 8):
        raise ValueError("Oracle requires native prelit world without normals")
    uv_sets = (flags >> 16) & 255
    if uv_sets != 1:
        raise ValueError("Oracle requires one explicit UV set")
    world_triangles = u32(data, start + 16)
    _, mat_start, mat_end = one(parts, 8)
    _, mat_header, _ = one(list(chunks(data, mat_start, mat_end)), 1)
    material_count = u32(data, mat_header)
    pending = [part for part in parts if part[0] in (9, 10)]
    native_parts = []
    commands = corners = 0
    while pending:
        kind, start, end = pending.pop()
        inner = list(chunks(data, start, end))
        if kind == 10:
            pending.extend(reversed([part for part in inner if part[0] in (9, 10)]))
            continue
        _, leaf, leaf_end = one(inner, 1)
        if leaf_end - leaf != 44:
            raise ValueError("Expected native leaf metadata")
        base, _, vertices = struct.unpack_from("<3I", data, leaf)
        if not vertices:
            continue
        _, ext_start, ext_end = one(inner, 3)
        extensions = list(chunks(data, ext_start, ext_end))
        _, bm, bm_end = one(extensions, 0x50e)
        bm_flags, mesh_count, _ = struct.unpack_from("<3I", data, bm)
        if bm_flags > 1 or not 0 < mesh_count <= 65536 or bm_end - bm != 12 + mesh_count * 8:
            raise ValueError("Expected bounded native BinMesh descriptor array")
        materials = [u32(data, bm + 16 + i * 8) for i in range(mesh_count)]
        if any(index > 0x7fffffff or index + base >= material_count for index in materials):
            raise ValueError("Oracle material index outside world table")
        _, plugin, plugin_end = one(extensions, 0x510)
        nested = list(chunks(data, plugin, plugin_end))
        if len(nested) != 1 or nested[0][0] != 1:
            raise ValueError("Expected one native-data struct")
        _, native_start, native_end = nested[0]
        native = data[native_start:native_end]
        stats = gate_native(native, mesh_count)
        commands += stats["primitives"]
        corners += stats["corners"]
        if commands > 1000000 or corners > 2000000:
            raise ValueError("Oracle aggregate command/corner work budget exceeded")
        native_parts.append(struct.pack("<2I", base, mesh_count) + struct.pack(f"<{mesh_count}I", *materials)
                            + struct.pack("<I", len(native) - 4) + native[4:])
        if len(native_parts) > 4096:
            raise ValueError("Oracle native-leaf budget exceeded")
    return (struct.pack("<2I", 0x314f5745, len(native_parts)) + b"".join(native_parts),
            {"declared_triangles": world_triangles, "native_leaves": len(native_parts),
             "primitive_commands": commands, "corners": corners})


def canonical_face(material, corners):
    # Normalize signed zero without discarding any other float32 bits.
    corners = tuple(tuple(0 if value == 0x80000000 else value for value in corner) for corner in corners)
    return (material,) + min(corners, corners[1:] + corners[:1], corners[2:] + corners[:2])


def read_faces(binary):
    if len(binary) < 28:
        raise ValueError("Oracle/probe output header absent")
    magic, vertices, triangles, degenerate, commands, lists, header_count = struct.unpack_from("<7I", binary)
    if magic != 0x314f574e or triangles > 1000000 or header_count > 4096:
        raise ValueError("Oracle/probe output header invalid")
    start = 28 + header_count * 12
    if start + triangles * 112 != len(binary):
        raise ValueError("Oracle/probe output has wrong length")
    headers = [struct.unpack_from("<3I", binary, 28 + i * 12) for i in range(header_count)]
    faces = Counter()
    for at in range(start, len(binary), 112):
        words = struct.unpack_from("<28I", binary, at)
        faces[canonical_face(words[0], (words[1:10], words[10:19], words[19:28]))] += 1
    return faces, {"vertices": vertices, "triangles": triangles, "degenerate": degenerate,
                   "primitive_commands": commands, "display_lists": lists, "native_leaves": header_count,
                   "native_headers": headers}


def dump_faces(path):
    model = json.loads(path.read_text(encoding="utf-8-sig"))
    vertices = [struct.unpack("<9I", struct.pack("<9f", *vertex)) for vertex in model["vertices"]]
    indices = model["indices"]
    faces = Counter()
    for mesh in model["meshes"]:
        begin, length = mesh["first_index"], mesh["index_count"]
        if length % 3 or begin + length > len(indices):
            raise ValueError("Port dump mesh bounds invalid")
        for at in range(begin, begin + length, 3):
            faces[canonical_face(mesh["material_index"], tuple(vertices[indices[at + i]] for i in range(3)))] += 1
    stats = {"vertices": len(vertices), "triangles": len(indices) // 3}
    decode_report = path.parent / "decode.json"
    if decode_report.is_file():
        decoded = json.loads(decode_report.read_text(encoding="utf-8-sig"))
        if decoded.get("passed") is not True or decoded.get("native") is not True:
            raise ValueError("Adjacent native decode report did not pass")
        for external_key, report_key in (("degenerate", "degenerate_triangles"),
                                         ("primitive_commands", "primitive_count"),
                                         ("display_lists", "display_list_count"),
                                         ("native_leaves", "populated_sector_count")):
            stats[external_key] = decoded[report_key]
    return faces, stats


def run(executable, arguments=(), source=None):
    completed = subprocess.run([str(executable), *map(str, arguments)], input=source,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=30, check=False)
    if completed.returncode:
        raise ValueError(f"{executable.name} failed: {completed.stderr.decode('utf-8', errors='replace').strip()}")
    return completed.stdout


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--oracle", type=Path, required=True)
    parser.add_argument("--source-cache", type=Path, required=True)
    choice = parser.add_mutually_exclusive_group(required=True)
    choice.add_argument("--port-probe", type=Path)
    choice.add_argument("--port-dump", type=Path)
    choice.add_argument("--port-dump-dir", type=Path)
    parser.add_argument("--report", type=Path)
    parser.add_argument("--port-root", type=Path)
    args = parser.parse_args()
    for name, expected in SOURCES.items():
        if hashlib.sha256((args.source_cache / name).read_bytes()).hexdigest() != expected:
            raise ValueError(f"Pinned original source differs: {name}")
    manifest = json.loads((args.oracle.parent / "build-manifest.json").read_text(encoding="utf-8-sig"))
    adapter = Path(__file__).resolve().parents[1] / "tools/native_world_oracle/Program.cs"
    if (manifest.get("commit") != COMMIT or manifest.get("sources") != SOURCES
            or manifest.get("adapter_sha256") != hashlib.sha256(adapter.read_bytes()).hexdigest()
            or manifest.get("executable_sha256") != hashlib.sha256(args.oracle.read_bytes()).hexdigest()
            or manifest.get("original_constructor_unmodified") is not True or manifest.get("fix_flag") is not False):
        raise ValueError("Oracle build manifest does not match pinned sources, current adapter, or executable")
    files = sorted(args.input.glob("*.RG1")) if args.input.is_dir() else [args.input]
    if not files or (args.port_dump and len(files) != 1):
        raise ValueError("Need source files; one explicit dump can compare only one file")
    results = []
    for path in files:
        gated, gate_stats = envelope(path)
        external_faces, external_stats = read_faces(run(args.oracle, source=gated))
        if args.port_probe:
            port_faces, port_stats = read_faces(run(args.port_probe, [path]))
        else:
            dump = args.port_dump if args.port_dump else args.port_dump_dir / path.stem / "decoded-world.json"
            port_faces, port_stats = dump_faces(dump)
        errors = []
        if external_faces != port_faces:
            errors.append("Oriented position/UV/RGBA/material face multisets differ")
        for key, value in port_stats.items():
            if external_stats.get(key) != value:
                errors.append(f"Counter/header mismatch: {key}")
        canonical = b"".join(struct.pack("<28II", face[0], *(word for corner in face[1:] for word in corner), count)
                              for face, count in sorted(external_faces.items()))
        result = {"source_name": path.name, "source_sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
                  "ok": not errors, "errors": errors, "gate": gate_stats,
                  "external": {key: value for key, value in external_stats.items() if key != "native_headers"},
                  "oriented_attribute_face_sha256": hashlib.sha256(canonical).hexdigest()}
        results.append(result)
    report = {"ok": all(item["ok"] for item in results), "external_project": "RenderWareFile",
              "external_commit": COMMIT, "external_constructor_unmodified": True, "fix_flag": False,
              "external_executable_sha256": manifest["executable_sha256"],
              "adapter_sha256": manifest["adapter_sha256"], "external_source_sha256": SOURCES,
              "scope": "Original native-data decoding plus authored strip-normalization adapter; no renderer/material oracle",
              "file_count": len(results), "triangle_count": sum(item["external"]["triangles"] for item in results),
              "primitive_count": sum(item["external"]["primitive_commands"] for item in results),
              "results": results}
    if args.report:
        if not args.port_root or not args.report.resolve().is_relative_to((args.port_root / "build").resolve()):
            raise ValueError("Private report must be inside explicit port-root/build")
        if args.report.suffix.lower() != ".json" or args.report.resolve() in {path.resolve() for path in files}:
            raise ValueError("Report must be distinct JSON output")
        if args.port_dump and args.report.resolve() == args.port_dump.resolve():
            raise ValueError("Report must not overwrite a model dump")
        if args.port_dump_dir and args.report.resolve().is_relative_to(args.port_dump_dir.resolve()):
            raise ValueError("Report must not overwrite the model-dump tree")
        if args.report.exists() and args.report.stat().st_nlink > 1:
            raise ValueError("Report must not overwrite linked data")
        args.report.parent.mkdir(parents=True, exist_ok=True)
        args.report.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in report.items() if key != "results"}, sort_keys=True))
    for result in results:
        if not result["ok"]:
            print(json.dumps(result, sort_keys=True))
    return 0 if report["ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
