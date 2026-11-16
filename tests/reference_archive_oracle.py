"""Compare local ONE extracts with an unchanged, separately built PRS decoder.

Public MIT-licensed Solybum/PRS sources are checksum-pinned and downloaded only
into ignored local/. This driver never links them into the port executable.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
COMMIT = "ff68a7fb25c327746ebd29ca5b89b561fd50c2fe"
SOURCES = {
    "Decompression.cs": "94790ff862bc4be8317ee3c84ebd701c7c0035001dff22c1f20d9327b5a29823",
    "Context.cs": "033891b656ebcffb8c20e7f6237c57be9c7936e18ea87b9d4c92e47937dadfbc",
}


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def archive_entries(path: Path):
    if path.stat().st_size > 256 * 1024 * 1024:
        raise ValueError("Archive exceeds independent oracle input budget")
    data = path.read_bytes()
    if len(data) < 24:
        raise ValueError("Archive is incomplete")
    kind, length, _ = struct.unpack_from("<III", data)
    if kind != 0 or length + 12 != len(data):
        raise ValueError("Expected one complete Heroes ONE outer chunk")
    kind, name_bytes, _ = struct.unpack_from("<III", data, 12)
    if kind != 1 or name_bytes != 256 * 64 or name_bytes + 24 > len(data):
        raise ValueError("Expected the fixed 256-name table")
    position = 24 + name_bytes
    entries, seen = [], set()
    while position < len(data):
        if len(data) - position < 12:
            raise ValueError("Incomplete archive entry header")
        ident, size, version = struct.unpack_from("<III", data, position)
        begin, end = position + 12, position + 12 + size
        if ident < 2 or ident >= 256 or ident in seen or end > len(data):
            raise ValueError("Invalid archive entry ID or bounds")
        seen.add(ident)
        name = data[24 + ident * 64:24 + (ident + 1) * 64]
        if b"\0" not in name:
            raise ValueError("Archive entry name is not terminated")
        name = name.split(b"\0", 1)[0].decode("ascii")
        if not name or name in (".", "..") or any(character in name for character in "/\\:"):
            raise ValueError("Archive entry name is not a safe basename")
        entries.append({"id": ident, "name": name, "version": version,
                        "compressed": data[begin:end]})
        position = end
    return data, entries


def find_compiler() -> str:
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    result = subprocess.run([str(vswhere), "-latest", "-products", "*", "-find",
                             "MSBuild/Current/Bin/Roslyn/csc.exe"], check=True, capture_output=True, text=True)
    candidates = result.stdout.strip().splitlines()
    if not candidates:
        raise RuntimeError("Visual Studio Roslyn C# compiler was not found")
    return candidates[0]


def build_oracle(work: Path) -> Path:
    work.mkdir(parents=True, exist_ok=True)
    for name, expected in SOURCES.items():
        destination = work / name
        if not destination.exists():
            url = f"https://raw.githubusercontent.com/Solybum/PRS/{COMMIT}/src/PRS/{name}"
            with urllib.request.urlopen(url, timeout=30) as response:
                contents = response.read()
            if digest(contents) != expected:
                raise RuntimeError(f"Independent PRS source hash mismatch: {name}")
            destination.write_bytes(contents)
        if digest(destination.read_bytes()) != expected:
            raise RuntimeError(f"Cached independent PRS source changed: {name}")
    # License is kept beside the separately fetched sources and executable.
    license_path = work / "LICENSE"
    if not license_path.exists():
        with urllib.request.urlopen(f"https://raw.githubusercontent.com/Solybum/PRS/{COMMIT}/LICENSE", timeout=30) as response:
            license_path.write_bytes(response.read())
    program = r'''using System;
using System.IO;
namespace PSO.PRS {
 internal static class Program {
  static int Main(string[] args) {
   try {
    if(args.Length!=2)return 2;
    Directory.CreateDirectory(args[1]);
    foreach(string name in Directory.GetFiles(args[0],"*.prs")) {
     byte[] input=File.ReadAllBytes(name); if(input.Length>67108864)throw new Exception("Input budget");
     Context context=new Context(input);int count=Decompression.Decompress(context,true);
     if(count<0||count>67108864)throw new Exception("Output budget");
     context.Reset();context.dst=new byte[count];int actual=Decompression.Decompress(context,false);
     if(actual!=count)throw new Exception("Size disagreement");
     File.WriteAllBytes(Path.Combine(args[1],Path.GetFileNameWithoutExtension(name)+".raw"),context.dst);
     Console.WriteLine(Path.GetFileNameWithoutExtension(name)+"|"+count+"|"+context.src_pos);
    }
    return 0;
   }catch(Exception error){Console.Error.WriteLine(error.Message);return 1;}
  }
 }
}
'''
    (work / "Program.cs").write_text(program, encoding="utf-8")
    executable = work / "ArchiveOracle.exe"
    with (work / "build.log").open("w", encoding="utf-8") as log:
        subprocess.run([find_compiler(), "/nologo", "/optimize+", "/target:exe", f"/out:{executable}",
                        str(work / "Program.cs"), *(str(work / name) for name in SOURCES)],
                       check=True, stdout=log, stderr=subprocess.STDOUT)
    return executable


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--port-directory", type=Path, required=True)
    parser.add_argument("--entry", type=int)
    parser.add_argument("--report", type=Path, required=True)
    args = parser.parse_args()
    report = args.report.resolve()
    if not report.is_relative_to((ROOT / "build").resolve()) or report.suffix.lower() != ".json":
        raise ValueError("Report must remain a JSON file in ignored build/")
    if report == args.input.resolve() or (report.exists() and report.stat().st_nlink > 1):
        raise ValueError("Report must not overwrite source or linked files")
    data, entries = archive_entries(args.input)
    if args.entry is not None:
        entries = [entry for entry in entries if entry["id"] == args.entry]
        if not entries:
            raise ValueError("Requested archive entry was not found")
    work = ROOT / "local/archive-oracle"
    executable = build_oracle(work)
    results = []
    with tempfile.TemporaryDirectory(prefix="compare-", dir=work) as temporary:
        temporary = Path(temporary)
        source, output = temporary / "source", temporary / "output"
        source.mkdir()
        output.mkdir()
        for entry in entries:
            (source / f"{entry['id']}.prs").write_bytes(entry["compressed"])
        process = subprocess.run([str(executable), str(source), str(output)], check=True, capture_output=True, text=True)
        sizes = {}
        for line in process.stdout.splitlines():
            ident, size, consumed = map(int, line.split("|"))
            sizes[ident] = (size, consumed)
        if len(sizes) != len(entries):
            raise RuntimeError("Independent decoder did not report every selected entry")
        for entry in entries:
            expected = (output / f"{entry['id']}.raw").read_bytes()
            port_file = args.port_directory / entry["name"]
            actual = port_file.read_bytes() if port_file.is_file() else None
            size, consumed = sizes[entry["id"]]
            if size != len(expected) or consumed > len(entry["compressed"]):
                raise RuntimeError("Independent decoder reported inconsistent lengths")
            results.append({"id": entry["id"], "name": entry["name"], "compressed_bytes": len(entry["compressed"]),
                            "consumed_compressed_bytes": consumed, "output_bytes": len(expected),
                            "reference_sha256": digest(expected), "port_sha256": digest(actual) if actual is not None else None,
                            "passed": actual == expected})
    failed = sum(not entry["passed"] for entry in results)
    result = {"schema_version": 1, "check": "Independent unchanged Solybum/PRS decoder versus local port extraction",
              "oracle_commit": COMMIT, "oracle_source_sha256": SOURCES,
              "input_name": args.input.name, "input_sha256": digest(data), "entry_count": len(results),
              "failed_entries": failed, "passed": failed == 0, "entries": results}
    report.parent.mkdir(parents=True, exist_ok=True)
    report.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(f"Independent ONE/PRS comparison: {len(results)} entries, {failed} differences")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
