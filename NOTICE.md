# Attribution

The unchanged reconstructed source compiled from the pinned public
Jovinull/sonicheroes checkout is copyright 2026 Jovinull and contributors, under
the contributor-source scope of its MIT license. This includes matrix and
RenderWare chunk routines, collision primitives and tree lookup, the PAD
normalizer and SET communication-list routines as each component is integrated.
See UPSTREAM_LICENSE.txt and
upstream.lock.json for attribution and exact source identities. Source comments
remain intact. The reference checkout is retrieved separately and is not
vendored as game data. This attribution does not extend that license to original
game assets, binaries or proprietary SDKs.

The native task runtime and SET-associated Sample2 component are semantic
adaptations of the same contributor-written Task.cpp, setObj.cpp and Sample2
sources, not unchanged-source compilations. They retain the narrow MIT contributor
attribution above. docs/TASK_RUNTIME_ADAPTATION.md and docs/SET_RUNTIME_ADAPTATION.md
record native object, memory, timing and safety changes separately from source
behavior.

Host adapters, tests, build scripts and diagnostic geometry are separate port
work. Mathematical expectations in host tests do not establish GameCube binary
or runtime equivalence.

Sonic Heroes and associated trademarks/assets remain the property of their
respective owners. This repository contains no original game assets, original
executables, leaked source or proprietary SDK distribution.
