# Sonic Heroes Windows port groundwork

This is a separate, early native Windows port project based on the public
[Jovinull/sonicheroes](https://github.com/Jovinull/sonicheroes) reconstruction.
It does **not** boot Sonic Heroes, display its menus or run a stage yet.

The first milestone compiles the upstream reconstructed matrix unit unchanged
on Windows, supplies explicit host math dependencies, and uses those transforms
in a small native Direct3D 11 graphics test. The second adds three unchanged
RenderWare chunk units and bounded Windows streams to inspect resource headers.
Test geometry is authored here; game assets and original binaries stay local
and are not included in this repository.

## Separation from current co-op work

The existing Windows game/co-op project remains at `C:\Users\dinar\HeroesStoryCoop`.
Claude is handling dgVoodoo2 there as the interim graphics route. This workspace
has its own source, build outputs and reference checkout. It does not patch,
launch or replace the user's installed co-op executable.

## Build

Windows, Visual Studio 2022 C++ Build Tools, Windows SDK and CMake are required.
The first target is Win32, preserving 32-bit contracts while gameplay portability
is assessed. A 64-bit game target has not been implemented.

```powershell
powershell -ExecutionPolicy Bypass -File scripts/fetch-upstream.ps1
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1
```

Run `build/win32/Release/HeroesPortHost.exe` for the diagnostic graphics window.
The build script also runs matrix execution and an offscreen D3D11 render/readback
check. Reports and images remain in the ignored build directory.

The first milestone passed 54 math checks and the render/readback check. A
separate 120-frame run also rendered through the local RTX 5080. See
[the milestone record](docs/STATUS.md) for evidence and remaining limits.

The resource milestone adds 25 checks and successfully inspected the headers
of 236 real standalone texture/model files. It does not decode or display their
payloads. All three CTest checks passed.

## Optional local reference data

To import your own North American GameCube revision 0 RVZ:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/import-reference.ps1 -ImagePath "C:\path\to\your-copy.rvz"
powershell -ExecutionPolicy Bypass -File scripts/inspect-reference-resources.ps1
```

The importer retrieves a checksum-pinned public analysis tool, retains the
image and extraction in ignored `orig/G9SE8P/`, checks the decompressed disc
hash and validates eighteen configured executable/module inputs. It does not
download a game or compiler. Existing different or incomplete inputs are
preserved and cause an error. See [reference validation](docs/REFERENCE_VALIDATION.md).

`HeroesResourceInspect.exe --input <file> [--report <metadata.json>]` runs the
bounded resource inspector on an explicit file. It reports top-level chunk
metadata only. Batch reports remain in ignored `build/`.

## Reference inputs and limits

The upstream target is North American GameCube `G9SE8P`, revision 0. The
user-supplied reference now passes its full-disc hash and all eighteen configured
original input hashes. The GameCube source build and objdiff have not been run;
the CodeWarrior toolchain is not configured. Runtime parity remains unverified.
Windows assets have not been shown to be interchangeable with GameCube assets.

Upstream final executable hashes do not establish complete reconstructed source:
its build can retain unreconstructed regions from the original game. Host
adapters are identified separately from compiled upstream source. They are not
claims of exact GameCube floating-point or camera behavior.

## Next milestones

1. Map archive contents and decode the first verified texture/model payload.
   Keep original files private and read-only; no assets or proprietary SDKs in commits.
2. Replace platform services at explicit OS, input, timing, file and renderer seams.
3. Resolve remaining source/ABI/module dependencies before attempting menu boot.
4. Load and validate one actual scene, then input/gameplay, saving and audio.

See `docs/PORTABILITY_AUDIT.md`, `docs/MATRIX_PORT.md`, `docs/RESOURCE_STREAM.md`
and `docs/WINDOWS_HOST.md`
for the exact current scope and unresolved assumptions. This is an unofficial
fan engineering project, unaffiliated with SEGA.
