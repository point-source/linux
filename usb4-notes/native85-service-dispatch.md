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


## Endpoint-lifetime reachability clarification

A subsequent read-only review narrowed the snapshot caveat above. An accepted
DPTX service being reset in place during host connect is **not established**
by the reviewed805/3378 Linux constructors. AFK is unchanged between those
commits. Its ordered per-endpoint receive queue serializes callbacks, init,
teardown and replies on that queue. The current DPTX constructor does not
select the compact same-logical-service replacement path, and does not enable
the compact teardown path that would disable a slot for reuse. Standard
teardown marks a service torn down without disabling that slot. An ordinary
fresh DPTX announcement therefore allocates another slot rather than resetting
the accepted slot in place.

Host connect runs outside that receive queue, so the entry check and callback
counter still are not a host-operation lifetime lease. Incoming teardown or
external OOB/unbind ownership remains outside this bounded conclusion. The
review does not prove every message interleaving safe or infer actual firmware
behavior. It corrects the earlier description of an inherited reset race:
that particular reset producer must first be shown reachable for DPTX.

No additional production patch or frozen85 build blocker follows from the
unestablished reset hypothesis. If live service reuse is later introduced,
first establish its selector/lifetime contract, then require immutable binding
generations and host-operation cancellation/drain before storage reuse. Do not
force an unreachable reset in a test and treat it as a demonstrated regression.
Same-DCP native handback after sticky borrowing remains unsupported; this
review does not remove that distinct limitation. Native85 runtime remains
unqualified until the separate actual boot/display test.

Inputs were the admitted local805/3378 AFK, DCP, DPTX and structural headers,
with the relevant allocation/teardown predicates independently checked. Private
review result SHA256:8cae784b5b7ff617cd1966e46e4b2b26f4042497d91b09b8246e93ccfed5f12f.
No firmware, held sources, new hardware observation, source edit or retest was
used. This is a scoped Linux source analysis, not a provenance certification.
