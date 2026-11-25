# Camera-slot math adaptation

The host component in `port/camera_slot.hpp` adapts `cameraSlotUpdate` from
`src/game/camera_slot_update.cpp` in Jovinull/sonicheroes. A separate upstream
file, `src/game/camera_slot_create.cpp`, documents heap allocation, publication
in the slot table and initialization of the timer to 30. The caller supplies
an existing slot to the Windows update.

The host API takes camera state, slot state, anchor, focus and output by
reference. The opt-in `stage_camera::Follow` binding supplies those values from
the active stage-team leader after each simulation tick. The static preview
camera continues to use `preview_input`.

The update preserves the reconstructed calculations for one-tenth smoothing of
three camera values, anchor-relative eye placement, optional vertical offset,
transition countdown and focus interpolation, near/far look behavior, the
slot timer's 0-to-30 movement and the one-fifth focus smoothing branch. It also
restores the supplied camera position into the output state and sign-extends
the two status bytes. The caller's values are committed only after all
resulting floating-point fields remain finite. A slot timer outside 0..30,
an unrepresentable transition decrement, or a non-finite input, squared
distance or result rejects the call before it changes caller state.

The vector normalization and length operations use host `std::sqrt`. The
reconstruction calls table-based RenderWare helpers, so the host behavior is a
semantic adaptation and does not establish bit-level math parity. The follow
rig's distance, height, turn rate and obstruction clearance are host-authored.
After a leadership handoff the follow rig also blends its focus from the
previous member to the new leader over four host ticks, restarting from the
current focus on repeated handoffs and ending when the factor reaches one or
the target is within one unit. `fn_8009AFF0` supplies the blend structure; the
step and duration are host choices. The original stage camera resources remain
undecoded and retail camera parity is unverified.

The source files are pinned by `upstream.lock.json` at commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. The focused Win32 test
`camera_slot_tests` checks smoothing, eye and look branches, the distance
threshold, counter and timer bounds, output status, restored position and
invalid-state rejection.
