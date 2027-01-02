# Experimental DPTX service dispatch

Audience: For LLMs. Assisted-By: LLM.

Source commit: 3378ee0e9c21ea0933da3624884292a71c22bb87, directly based on
805fd8e916a1a5abaca26e4a711c3786083dd4d2. The experimental switch previously
sent every DPTX service through the restricted tunnel handler. This patch
classifies accepted services individually so an unrelated DCP can continue
using the existing native callback implementation.

With the switch enabled, callback admission checks the current endpoint,
accepted embedded port, service address and cookie. Native callbacks take a
short lease under the link lock, then execute the unchanged native body without
that lock. A tunnel reservation becomes sticky and waits through EAGAIN for
all native callbacks on the same DCP, across both ports, to drain. The last
native exit schedules existing deferred work. The restricted callback body is
unchanged. Sticky service addresses remain guarded after withdrawal so AFK
slot reuse cannot silently change their role. No firmware operation or host
mutex wait was added under the link lock.

The read-only parameter remains opt-in. Its false value retains the previous
native callback body and existing claim eligibility. This is not a default
policy change, removal of every private boot requirement, or DP conformance
claim. Same-DCP native handback and replacement after a sticky reservation are
not supported; a canceled EAGAIN reservation also remains sticky. The native
connect entry checks stale bindings, but a concurrent AFK reset after that
snapshot remains an inherited, unqualified race. These limits remain work.

The final normal ARM64/QEMU run passed all57 individual cases:31 clock and26
host, zero failures/skips/crashes/parser errors, complete records and no log
loss or matched kernel WARNING/BUG/Oops/panic/lockdep pattern. All54 prior
cases and411 prior assertion expressions were retained, including468 setter
wire/cache/canary comparisons. Three added cases cover accepted bindings and
sticky reuse, cross-port native drain/last-exit scheduling, and sibling-DCP
independence with error unwind. Final checkpatch has zero errors/warnings.

An earlier run passed all54 original cases but failed two new PHY-dependent
cases because GENERIC_PHY was disabled, selecting the normal error stubs. That
failure remains preserved. Enabling the standard visible PHY Core dependency
made the same driver and assertions pass. A final comment-format-only rerun
again passed57/57 using exactly the committed source blobs. No test assertion
or production path was weakened to obtain the result. Normal APPLE_DART=y,
Rust and lock checking were retained.

Canonical private final result SHA256:
9c25fe1438af9b56fcf6517ed0e76cefa512bbab20576aee274c135ab31b96c0.
Raw captures, images, credentials and signing material are not published.

The native lab85 build and hardware validation are pending. The actual machine
remains on lab84 with the direct LG running5120x2160@72 RGB10 PQ/BT2020 HDR.
The separate single lab84 sleep control and its retirement/restoration evidence
remain recorded in native84-hdr-s2idle-control.md. Software tests do not prove
physical wake reliability, arbitrary monitors/docks, native coexistence, or
upstream readiness. macOS and the live display were preserved.

This is scoped generic Linux software work using admitted Gravity/Linux source
and local model tests. The existing provenance hold is unchanged; excluded
resource/audio material was not used or requalified. No human review, DCO or
whole-history provenance certification is asserted. No PR is opened.
