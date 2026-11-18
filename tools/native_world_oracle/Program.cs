// Authored adapter. The separate cached RenderWareFile files compile unchanged.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using RenderWareFile;
using RenderWareFile.Sections;

internal static class Program
{
    private static uint Bits(float value)
    {
        if (float.IsNaN(value) || float.IsInfinity(value)) throw new InvalidDataException("Non-finite oracle attribute");
        return BitConverter.ToUInt32(BitConverter.GetBytes(value), 0);
    }
    private static uint[] Vertex(NativeDataGC native, int[] corner)
    {
        var position = ((Vertex3Declaration)native.declarations[0]).entryList[corner[0]];
        var color = ((ColorDeclaration)native.declarations[1]).entryList[corner[1]];
        var uv = ((Vertex2Declaration)native.declarations[2]).entryList[corner[2]];
        return new[] { Bits(position.X), Bits(position.Y), Bits(position.Z), Bits(uv.X), Bits(uv.Y),
            Bits(color.R / 255.0f), Bits(color.G / 255.0f), Bits(color.B / 255.0f), Bits(color.A / 255.0f) };
    }
    private static bool SamePosition(uint[] first, uint[] second)
    {
        // Bitwise signed zero differs; numeric position equality does not.
        return Enumerable.Range(0, 3).All(i => BitConverter.ToSingle(BitConverter.GetBytes(first[i]), 0) ==
            BitConverter.ToSingle(BitConverter.GetBytes(second[i]), 0));
    }
    private static int Main()
    {
        try
        {
            if (!BitConverter.IsLittleEndian) throw new NotSupportedException("Oracle requires a little-endian host");
            var faces = new List<uint[]>(); var headers = new List<uint[]>();
            uint vertices = 0, degenerates = 0, primitives = 0, displayLists = 0;
            using (var input = new BinaryReader(Console.OpenStandardInput()))
            {
                if (input.ReadUInt32() != 0x314f5745u) throw new InvalidDataException("Missing gated envelope");
                uint leafCount = input.ReadUInt32();
                if (leafCount > 4096) throw new InvalidDataException("Oracle leaf budget exceeded");
                for (uint leaf = 0; leaf < leafCount; ++leaf)
                {
                    uint materialBase = input.ReadUInt32(); uint meshCount = input.ReadUInt32();
                    if (meshCount > 65536) throw new InvalidDataException("Oracle mesh budget exceeded");
                    var materials = new List<int>();
                    for (uint mesh = 0; mesh < meshCount; ++mesh) materials.Add(input.ReadInt32());
                    uint size = input.ReadUInt32();
                    if (size > 64u * 1024u * 1024u) throw new InvalidDataException("Oracle input budget exceeded");
                    byte[] buffer = input.ReadBytes(checked((int)size));
                    if (buffer.Length != size) throw new EndOfStreamException();
                    Shared.MaterialList = materials; // fresh leaf-local order, including duplicate IDs
                    NativeDataGC native;
                    using (var stream = new MemoryStream(buffer, false))
                    using (var reader = new BinaryReader(stream))
                        native = new NativeDataGC(reader, false); // original constructor, no retry or patches
                    headers.Add(new[] { (uint)unchecked((ushort)native.unknown1),
                        (uint)unchecked((ushort)native.meshIndex), unchecked((uint)native.unknown2) });
                    var used = new HashSet<string>();
                    foreach (var mesh in native.triangleDeclarations)
                    {
                        ++displayLists;
                        foreach (var strip in mesh.TriangleListList)
                        {
                            ++primitives;
                            if (strip.setting != 0x98 || strip.setting2 != 0) throw new InvalidDataException("Oracle gate mismatch");
                            var expanded = new List<uint[]>();
                            foreach (int[] corner in strip.entries)
                            {
                                used.Add(string.Join(",", corner.Select(v => v.ToString(CultureInfo.InvariantCulture))));
                                expanded.Add(Vertex(native, corner));
                            }
                            for (int i = 2; i < expanded.Count; ++i)
                            {
                                // HPP's documented strip order. Parity advances before degeneracy filtering.
                                uint[] a = expanded[i - 2], b = expanded[(i & 1) == 0 ? i - 1 : i], c = expanded[(i & 1) == 0 ? i : i - 1];
                                if (SamePosition(a, b) || SamePosition(b, c) || SamePosition(c, a)) { ++degenerates; continue; }
                                var face = new List<uint> { checked(materialBase + (uint)mesh.MaterialIndex) };
                                face.AddRange(a); face.AddRange(b); face.AddRange(c); faces.Add(face.ToArray());
                            }
                        }
                    }
                    vertices = checked(vertices + (uint)used.Count);
                }
                if (input.BaseStream.ReadByte() != -1) throw new InvalidDataException("Envelope has undeclared trailing bytes");
            }
            using (var output = new BinaryWriter(Console.OpenStandardOutput()))
            {
                output.Write(0x314f574eu); output.Write(vertices); output.Write((uint)faces.Count); output.Write(degenerates);
                output.Write(primitives); output.Write(displayLists); output.Write((uint)headers.Count);
                foreach (uint[] header in headers) foreach (uint word in header) output.Write(word);
                foreach (uint[] face in faces) foreach (uint word in face) output.Write(word);
            }
            return 0;
        }
        catch (Exception error) { Console.Error.WriteLine(error.GetType().Name + ": " + error.Message); return 1; }
    }
}
