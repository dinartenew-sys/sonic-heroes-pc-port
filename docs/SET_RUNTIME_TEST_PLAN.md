# Independent source-derived SET lifecycle acceptance

This plan precedes the native API/implementation. Expectations are authored
from pinned setObj.cpp, sample2_object.cpp and the player-history indexing body.
No game asset, original executable or gameplay capture is a test fixture.

Exercise the real parser with sparse slots 499 and 2047, plus a condition-bit-1
slot whose serialized list/type bytes are both zero. Explicit host Sample2
selection must not invent a mapping from the registration record's 0xfffe or
the parser's object ID. Unrequested opaque inactive payloads remain preserved.

Run literal flag rows through binding, ordinary destruction in mode zero and
mode one, and SetEnd. SetInit sets bit2 and clears bit4. Ordinary SetDestroy
clears bits2/4 and association; bit0x10 clears and frees original work; mode1
also clears membership1 and frees remaining work. SetEnd always clears1, runs
SetDestroy, frees remaining work and rebuilds the communication ID. It does not
request task destruction. Source association and native ownership lease differ
after End; rebinding must wait for the old native task to die.

Verify normal range uses 100*(range+1), inclusive squared-distance comparison
and bit0x400 bypass. The WithoutIgnore variant uses 100*range and ignores that
bypass. Explicit squared-radius helper uses its caller radius. Source distance
association is z*z+(x*x+y*y). Cover exact boundary, just outside, range0, range255,
both teams, selected leaders/member indices and ring-current versus stale
history. Invalid indices and nonfinite consumed inputs must fail visibly before
mutating state. Owned snapshots must survive caller mutation/destruction.

Sample2 copies position/rotation during construction. Its source OnEdit is
always zero; Exec otherwise increments Y by0x38e, preserving other fields, and
computes an unused delta. Check native explicit modulo32 arithmetic at signed
overflow with literal bit patterns and a 600-pass result. A range/kill event
sets deferred task kill: the first Exec keeps storage alive, the next sweep
destroys/unbinds it. Dormant source editing must not become invented behavior.

Check failed native allocation/construction/publication leaves exact flags,
association, communication and work unchanged; retry works. Duplicate bindings,
foreign/stale handles, invalid parent/slot, context facade destruction before
tasks, task runtime destruction before facade, repeated cleanup, and retained
work require balanced actual native storage. Communication snapshots must match
independent ordered slot filtering before/after End and keep value lifetimes.
No fabricated allocator, timer or console service symbol is permitted.

Use strict Win32 Release/Debug and retained production link maps. Where available,
instrument native ownership runs with AddressSanitizer. This is an explicit host
activation slice, not the missing automatic generator or running-stage gate8.
