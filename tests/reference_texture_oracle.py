"""Optional independent TXD comparison with an unchanged Dolphin decoder.

Downloads public GPL source into ignored local/ only. No Dolphin implementation
is embedded in this repository or linked into the MIT-licensed port.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
COMMIT = "d5a4f48d9b852d26db045831009759e79e508034"
SOURCES = {
    "TextureDecoder_Generic.cpp": "743ef3bd214ab958aa7a6a06119a23aaa4ae9a7eeb165d8847784844081a2ffc",
    "TextureDecoder_Util.h": "49f30c4eaa4a2b59788dee9d1847b02b378e1a0dd5845ad918bb5bea1ada24a9",
    "LookUpTables.h": "b5167b2c5202a8641e5bbb10e232f5d0d3ef177e395d4c84f6e29aaef3cc26ea",
}


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def chunks(data: bytes, start: int, end: int):
    """Independent structural parser, not the port's reconstructed reader."""
    while start < end:
        if end - start < 12:
            raise ValueError("Incomplete RenderWare header")
        kind, length, version = struct.unpack_from("<III", data, start)
        payload = start + 12
        following = payload + length
        if following > end:
            raise ValueError("RenderWare payload crosses its enclosing chunk")
        yield kind, payload, following, version
        start = following


def native_texture(path: Path, index: int):
    if path.stat().st_size > 256 * 1024 * 1024:
        raise ValueError("Input exceeds oracle file budget")
    data = path.read_bytes()
    outer = list(chunks(data, 0, len(data)))
    if len(outer) != 1 or outer[0][0] != 22:
        raise ValueError("Expected one texture dictionary")
    children = list(chunks(data, outer[0][1], outer[0][2]))
    native = [part for part in children if part[0] == 21]
    if index < 0 or index >= len(native):
        raise ValueError("Texture index outside dictionary")
    structures = [part for part in chunks(data, native[index][1], native[index][2]) if part[0] == 1]
    if len(structures) != 1:
        raise ValueError("Expected one native texture structure")
    _, start, end, _ = structures[0]
    if end - start < 108:
        raise ValueError("Incomplete native GameCube texture structure")
    platform = struct.unpack_from(">I", data, start)[0]
    if platform != 6:
        raise ValueError("Expected GameCube native platform 6")
    name = data[start + 24:start + 56].split(b"\0", 1)[0].decode("ascii", "replace")
    raster = start + 88
    flags, width, height, depth, levels, gx_format, palette_format, _ = struct.unpack_from(">IHHBBBBI", data, raster)
    cursor = raster + 16
    palette_length = (1 << depth) * 2 if flags & 0x6000 else 0
    if palette_length > 32768 or cursor + palette_length + 4 > end:
        raise ValueError("Invalid or incomplete palette")
    palette = data[cursor:cursor + palette_length]
    cursor += palette_length
    pixel_length = struct.unpack_from(">I", data, cursor)[0]
    cursor += 4
    if cursor + pixel_length != end:
        raise ValueError("Native pixel block does not exactly fill structure")
    geometry = {0: (8, 8, 32), 1: (8, 4, 32), 2: (8, 4, 32),
                3: (4, 4, 32), 4: (4, 4, 32), 5: (4, 4, 32),
                6: (4, 4, 64), 8: (8, 8, 32), 9: (8, 4, 32),
                10: (4, 4, 32), 14: (8, 8, 32)}
    if gx_format not in geometry or not width or not height or width * height > 16 * 1024 * 1024:
        raise ValueError("Unsupported GX format or dimensions")
    minimum_palette = {8: 32, 9: 512, 10: 32768}.get(gx_format, 0)
    if len(palette) < minimum_palette or (minimum_palette and palette_format not in (0, 1, 2)):
        raise ValueError("Indexed texture has an incomplete or unsupported palette")
    block_width, block_height, block_bytes = geometry[gx_format]
    padded_width = (width + block_width - 1) // block_width * block_width
    padded_height = (height + block_height - 1) // block_height * block_height
    level_length = padded_width // block_width * (padded_height // block_height) * block_bytes
    if level_length > pixel_length:
        raise ValueError("Incomplete base level")
    metadata = {"input_name": path.name, "input_sha256": sha256(data), "texture_index": index,
                "name": name, "width": width, "height": height, "gx_format": gx_format,
                "palette_format": palette_format, "mip_levels": levels,
                "padded_width": padded_width, "padded_height": padded_height}
    return metadata, data[cursor:cursor + level_length], palette


def cmake_executable() -> str:
    executable = shutil.which("cmake")
    if executable:
        return executable
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    result = subprocess.run([str(vswhere), "-latest", "-products", "*", "-find",
                             "Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"],
                            check=True, capture_output=True, text=True)
    found = result.stdout.strip().splitlines()
    if not found:
        raise RuntimeError("Visual Studio CMake support is required")
    return found[0]


def build_oracle(work: Path) -> Path:
    source = work / "source"
    include = work / "include"
    source.mkdir(parents=True, exist_ok=True)
    for name, expected in SOURCES.items():
        target = source / name
        if not target.exists():
            url = f"https://raw.githubusercontent.com/dolphin-emu/dolphin/{COMMIT}/Source/Core/VideoCommon/{name}"
            with urllib.request.urlopen(url, timeout=30) as response:
                downloaded = response.read()
            if sha256(downloaded) != expected:
                raise RuntimeError(f"Pinned Dolphin download hash mismatch: {name}")
            target.write_bytes(downloaded)
        if sha256(target.read_bytes()) != expected:
            raise RuntimeError(f"Cached Dolphin source hash mismatch: {name}")
    # These are independently authored compile interfaces, not replacement codecs.
    # Pixel conversions and lookup tables come from the unchanged GPL sources.
    headers = {
        "Common/CommonTypes.h": "#pragma once\n#include <cstdint>\nusing u8=std::uint8_t; using u16=std::uint16_t; using u32=std::uint32_t;\n",
        "Common/CPUDetect.h": "#pragma once\n",
        "Common/Swap.h": "#pragma once\n#include <intrin.h>\n#include <cstdint>\nnamespace Common { inline std::uint16_t swap16(std::uint16_t v) { return _byteswap_ushort(v); } }\n",
        "VideoCommon/VideoConfig.h": "#pragma once\n",
        "VideoCommon/TextureDecoder.h": """#pragma once
#include "Common/CommonTypes.h"
enum class TextureFormat { I4=0,I8=1,IA4=2,IA8=3,RGB565=4,RGB5A3=5,RGBA8=6,C4=8,C8=9,C14X2=10,CMPR=14,XFB=15 };
enum class TLUTFormat { IA8=0,RGB565=1,RGB5A3=2 };
void TexDecoder_DecodeXFB(u8*,const u8*,u32,u32,u32);
void _TexDecoder_DecodeImpl(u32*,const u8*,int,int,TextureFormat,const u8*,TLUTFormat);
""",
    }
    for relative, contents in headers.items():
        target = include / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(contents, encoding="utf-8")
    for name in ("TextureDecoder_Util.h", "LookUpTables.h"):
        shutil.copyfile(source / name, include / "VideoCommon" / name)
    harness = r'''#include "VideoCommon/TextureDecoder.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
void TexDecoder_DecodeXFB(u8*,const u8*,u32,u32,u32) { throw std::runtime_error("XFB is outside this oracle"); }
std::vector<u8> Read(const wchar_t* name) { std::ifstream file(std::filesystem::path(name),std::ios::binary); if(!file) throw std::runtime_error("Input open failed"); return {std::istreambuf_iterator<char>(file),{}}; }
int wmain(int argc,wchar_t** argv) {
  try {
    if(argc!=8) return 2;
    const int format=std::stoi(argv[1]),width=std::stoi(argv[2]),height=std::stoi(argv[3]),paletteFormat=std::stoi(argv[4]);
    if(width<1||height<1||width>16384||height>16384||static_cast<unsigned long long>(width)*height>16777216) return 2;
    const auto pixels=Read(argv[5]),palette=Read(argv[6]);
    std::vector<u32> result(static_cast<std::size_t>(width)*height);
    _TexDecoder_DecodeImpl(result.data(),pixels.data(),width,height,static_cast<TextureFormat>(format),palette.data(),static_cast<TLUTFormat>(paletteFormat));
    std::ofstream output(std::filesystem::path(argv[7]),std::ios::binary);
    output.write(reinterpret_cast<const char*>(result.data()),static_cast<std::streamsize>(result.size()*4));
    return output?0:1;
  } catch(...) { return 1; }
}
'''
    (work / "oracle.cpp").write_text(harness, encoding="utf-8")
    cmake = """cmake_minimum_required(VERSION 3.21)
project(DolphinTextureOracle LANGUAGES CXX)
add_executable(DolphinTextureOracle oracle.cpp source/TextureDecoder_Generic.cpp)
target_include_directories(DolphinTextureOracle PRIVATE include)
target_compile_features(DolphinTextureOracle PRIVATE cxx_std_20)
target_compile_options(DolphinTextureOracle PRIVATE /W4 /utf-8)
"""
    (work / "CMakeLists.txt").write_text(cmake, encoding="utf-8")
    executable = cmake_executable()
    log = work / "build.log"
    with log.open("w", encoding="utf-8") as output:
        subprocess.run([executable, "-S", str(work), "-B", str(work / "build"), "-G", "Visual Studio 17 2022", "-A", "Win32"], check=True, stdout=output, stderr=subprocess.STDOUT)
        subprocess.run([executable, "--build", str(work / "build"), "--config", "Release", "--parallel", "1", "--", "/nodeReuse:false"], check=True, stdout=output, stderr=subprocess.STDOUT)
    return work / "build/Release/DolphinTextureOracle.exe"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--index", type=int, default=0)
    parser.add_argument("--port-rgba", type=Path, required=True)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = args.report.resolve()
    if not (report.is_relative_to((ROOT / "build").resolve()) or report.is_relative_to((ROOT / "local/reports").resolve())):
        raise ValueError("Oracle report must remain inside ignored build/ or local/reports/")
    if report.suffix.lower() != ".json" or report == args.input.resolve() or report == args.port_rgba.resolve():
        raise ValueError("Report must be a separate JSON output")
    if report.exists() and report.stat().st_nlink > 1:
        raise ValueError("Report must not overwrite a linked file")
    metadata, pixels, palette = native_texture(args.input, args.index)
    work = ROOT / "local/texture-oracle"
    executable = build_oracle(work)
    # Each comparison has its own ignored files; no original is changed.
    with tempfile.TemporaryDirectory(prefix="compare-", dir=work) as temporary:
        temporary = Path(temporary)
        pixel_path, palette_path, output_path = (temporary / name for name in ("pixels.bin", "palette.bin", "dolphin.rgba"))
        pixel_path.write_bytes(pixels)
        palette_path.write_bytes(palette)
        subprocess.run([str(executable), str(metadata["gx_format"]), str(metadata["padded_width"]),
                        str(metadata["padded_height"]), str(metadata["palette_format"]),
                        str(pixel_path), str(palette_path), str(output_path)], check=True)
        padded = output_path.read_bytes()
    width, height, padded_width = metadata["width"], metadata["height"], metadata["padded_width"]
    expected = b"".join(padded[y * padded_width * 4:y * padded_width * 4 + width * 4] for y in range(height))
    actual = args.port_rgba.read_bytes()
    different = sum(a != b for a, b in zip(expected, actual)) + abs(len(expected) - len(actual))
    result = {"schema_version": 1, "check": "Independent unchanged Dolphin generic GX decoder; base-level RGBA only",
              "dolphin_commit": COMMIT, "dolphin_source_sha256": SOURCES, "texture": metadata,
              "expected_bytes": len(expected), "actual_bytes": len(actual), "different_bytes": different,
              "dolphin_rgba_sha256": sha256(expected), "port_rgba_sha256": sha256(actual), "passed": different == 0}
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Dolphin comparison: {metadata['name']} {width}x{height}, {different} different RGBA bytes")
    return 0 if different == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
