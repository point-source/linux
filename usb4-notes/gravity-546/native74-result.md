# Native74: retained-link sleep recovery succeeds

For Humans.

The new kernel boots with its original Linux bundles restored, stock
saved default retained, rollback verified and all seven Apple read-only
guards active. Initial direct attachment supplies native EDID with valid
checksums, HBR3x4 and exactly one physical clock setup. It initially chooses
72Hz RGB10 SDR; a normal desktop request then selects72Hz RGB10 PQ HDR.
Camera frames confirm visible video. This is not a claim of automatic
HDR preference selection on first attachment.

The first wake attempt was manually interrupted after2.682 seconds.
Both screens and HDR recovered, but the active link never shut down and
no zero-lane callbacks occurred. Its timing assertion correctly failed.
It is excluded from the idle-budget proof and its receipts stay unchanged.

A separate full attempt resumes automatically in20.755 seconds on the same
boot, with one successful suspend and no new failed suspend. The trace
captures the previously failing ordered shutdown. Zero lanes and zero
rate are accepted with reply code0; the accepted HBR3x4 idle pair survives
while the actual active pair becomes0/0. No clock preparation is requested
for that shutdown. The completed idle pair is then available for proposal
validation, and the retained route reaches AWAIT_MODE for reprobe.

The first full wake request passes both connector checks. Both display
power-on callbacks run and both modesets return0. Real lane/rate callbacks
restore active HBR3x4, final mode confirmation succeeds and external frame
submissions are accepted. The driver selects5120x2160 at72Hz, RGB10, PQ.
Both cached DRM links areGOOD and HDR metadata is present. The camera
confirms visible video after wake. No panel-only fallback is needed.

Wake performs one successful provider ensure after normal CM resume,
validating the existing ready source; it makes zero physical clock calls.
That differs from a new source activation and is not a replay of clock
setup. No fake active link, maximum-limit fallback, GOOD property write
or display-specific exception is used.

One fresh normal power-off/reconnect also succeeds: withdrawal returns0
before power-on is allowed, a fresh source/clock/mode completes, and the
LG returns at72Hz PQ HDR withGOOD links. All observers close without trace
loss and camera settings are restored. Saved profile bytes are preserved.

This validates direct LG sleep recovery and reconnect on the tested
T6041 port. It does not establish other ports, Dell, docks, multiple
streams or general production readiness. Lab integration and its explicit
controls remain; targeted fixture updates and generic transport/recovery
integration are still required. No PR has been opened. Raw recordings,
scene images, boot identifiers and signing material stay private.
