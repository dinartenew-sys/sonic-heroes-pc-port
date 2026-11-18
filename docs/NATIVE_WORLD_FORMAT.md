# Supported GameCube native world format

This describes the bounded static-preview reader in `port::native_world`. It is new host code, separate from the standard portable-sector reader. It does not execute the original GX renderer, load collision, or reproduce material effects, visibility, animation, and gameplay.

## Container and byte order

RenderWare chunk headers and the ordinary world, material, plane, leaf, and BinMesh structs use little endian values. The current reader accepts a single world chunk (type 11), a 64-byte world struct, native family bits `flags & 0x0f000000 == 0x01000000`, and zero embedded collision bytes. World positions and inverse-origin metadata remain separate; no normalization is applied to decoded coordinates.

The world tree is traversed iteratively. Plane chunks (10) have a 24-byte struct and two correctly typed branches. Native leaf chunks (9) have a 44-byte struct containing the material window, declared triangle/vertex counts, two bounds vectors, and two opaque words. Leaf counts sum to the world declaration. Empty leaves are counted and require empty BinMesh data. Normals and more than one UV set are rejected.

A populated leaf extension contains BinMesh plugin `0x50e` and NativeData plugin `0x510`. Native BinMesh stores three LE32 values (flags, mesh count, total index count), followed by one pair of LE32 values (index count, material ID) per mesh. It has **no serialized index arrays**. Only flags 0/1 are accepted. BinMesh mesh order supplies the material order for native display lists. A nonzero material-window base is applied as an explicit host contract; the validated local corpus uses zero bases.

## NativeData struct

The NativeData plugin must contain exactly one nested struct (type 1):

| Field | Encoding |
| --- | --- |
| platform | LE32, must be 6 (GameCube) |
| native header byte length | LE32 |
| data blob byte length | LE32 |
| native header | described below |
| data blob | exactly the declared length |

The native header uses big endian values:

| Field | Encoding |
| --- | --- |
| unknown1 | BE16, retained without assigning semantics |
| mesh index | BE16, retained |
| unknown2 | BE32, retained without assigning semantics |
| attribute descriptor count | BE32 |
| attribute descriptors | 8 bytes each |
| display-list ranges | two BE32 values each; count comes from BinMesh |

The header length must be exactly `12 + 8 * attributeCount + 8 * meshCount`. An attribute descriptor is `{offset: BE32, attribute: U8, stride: U8, indexType: U8, unknown: U8}`. A display-list range is `{offset: BE32, length: BE32}`. **All offsets and lengths are byte offsets relative to the start of the data blob.** There is no implicit word scaling or per-corner matrix byte.

## Attribute subset

Descriptors must appear in increasing attribute order, with POS first. Required descriptors must agree with world prelit/UV flags. The supported encodings are:

| GX attribute | Meaning | Element data | Minimum stride |
| --- | --- | --- | --- |
| 9 | POS | 3 BE float32 values | 12 bytes |
| 11 | CLR0 | 4 unsigned RGBA bytes | 4 bytes |
| 13 | TEX0 | 2 BE float32 values | 8 bytes |

Index type 2 is unsigned U8; type 3 is unsigned BE16. Each descriptor controls its own index width and byte stride. Direct attributes, missing POS, duplicates, out-of-order descriptors, nonzero descriptor trailing bytes, unsupported semantics, and too-small strides fail explicitly. There is no retry that guesses another corner layout.

Native arrays do not store explicit element counts. The reader bounds an array by the next higher resource start (another array or display list), or the data-blob end. Every referenced element must satisfy `arrayOffset + unsignedIndex * stride + componentWidth <= arrayEnd`, using wide arithmetic. Array starts inside display lists, ambiguous shared starts, overlapping display-list ranges, and non-finite position/UV values fail. Padding can exist inside an inferred array window; unreferenced padding is never interpreted as additional vertices.

## GX commands and geometry

The reader accepts zero-valued GX_NOP/padding and three VAT-0 primitive opcodes:

| Opcode | Primitive | Expansion |
| --- | --- | --- |
| `0x90` | triangles | consecutive groups of three corners |
| `0x98` | triangle strip | alternating winding for each successive corner |
| `0xa0` | triangle fan | first corner joined to successive adjacent corners |

Every command has an **unsigned BE16 corner count**. Triangle counts must be divisible by three; all supported commands need at least three corners. Each corner contains one unsigned index per descriptor, in descriptor order. Unknown opcodes, nonzero VAT indices, truncated command headers/indices, or counts outside limits fail. There are no hidden or skipped corner bytes.

The output expands separate POS/CLR/UV indices into `model::Vertex`, deduplicated by the complete index tuple within each leaf. Triangle strips retain parity across degenerate connectors. A candidate triangle with any two exactly identical positions is dropped and counted as degenerate; there is no epsilon or broad collinearity filter. Material draw ranges retain native mesh order. Model bounds come from referenced positions.

## Counts and limits

Declared leaf/world counts, native draw-command counts, BinMesh counts, and expanded vertex counts have different roles. BinMesh index counts describe the original mesh representation; optimized GX lists may use a different number of corners. The reader verifies internal BinMesh totals but does not require them to equal GX corner counts, and does not invent faces to match the world triangle declaration. It exposes declared triangles/vertices, emitted nondegenerate triangles, dropped repeated-position candidates, primitive counts, display-list counts, and retained opaque native headers separately.

Limits bound input bytes, declared and expanded vertices, declared and candidate triangles, tree nodes, materials, display lists, commands, and corners per command. Candidate-triangle limits include discarded degenerates. Failures return an error and an empty model; partial preview geometry is never reported as success. Defaults are suitable for static inspection, not an allocation contract for arbitrary games.

## Evidence and external reader limitations

The stream layout is corroborated by [RenderWareFile NativeDataGC.cs](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Other/NativeDataGC.cs), its native wrapper and BinMesh reader at the same revision, plus [libogc GX declarations](https://github.com/devkitPro/libogc/blob/ef718e2d7df5e5b1750a9e1a67c17350bdd30d3e/gc/ogc/gx.h) and [GX_Begin](https://github.com/devkitPro/libogc/blob/ef718e2d7df5e5b1750a9e1a67c17350bdd30d3e/libogc/gx.c#L2642). This implementation does not copy those source files or link their code.

That RenderWareFile reader uses only the low byte of the GX corner count, reads U16 indices as signed, ignores declared strides, and can retry with an unexplained extra corner byte. It is therefore a useful constrained comparison for canonical small inputs, not a general correctness oracle. Authored tests exercise unsigned indices above 32767, commands above 255 corners, and padded strides independently of those assumptions. Only canonical float/RGBA/float streams have local original-data evidence; additional native encodings must be investigated and added explicitly.
