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

The native task runtime and SET-associated System1 and Sample2 classes adapt
the contributor-written Task.cpp, setObj.cpp and the two object classes under
the MIT contributor attribution above. The shared stage prolog and registration
sources are also credited to Jovinull and contributors. docs/TASK_RUNTIME_ADAPTATION.md,
docs/SET_RUNTIME_ADAPTATION.md and docs/STAGE_GENERATOR.md identify the source
behavior, native changes and local reference checks.

The native camera-slot update adapts the contributor-written
`src/game/camera_slot_update.cpp` under the same MIT attribution.
See docs/CAMERA_SLOT_ADAPTATION.md for the source and host math contracts.

The character hierarchy traversal follows the contributor-written
`fn_8013EFA0.cpp` under the same MIT attribution. The port's character stream
readers and pose calculations also refer to aap/librw, copyright 2014 aap
(MIT). The source identities and license are in docs/CHARACTER_ANIMATION.md.

The team controls use formation codes and follower arithmetic from the
contributor-written sources listed in docs/STAGE_TEAM.md under the Jovinull
MIT attribution above.

The spring task adapts registration, orientation, power, per-player cooldown and
deformation from the contributor-written spring and player-vector sources under
the same MIT attribution. docs/STAGE_SPRINGS.md distinguishes those semantics from the
host's contact shape, control policy and diagnostic rendering.

Host adapters, tests, build scripts and diagnostic geometry are separate port
work. Mathematical expectations in host tests do not establish GameCube binary
or runtime equivalence.

Sonic Heroes and associated trademarks/assets remain the property of their
respective owners. This repository contains no original game assets, original
executables, leaked source or proprietary SDK distribution.
