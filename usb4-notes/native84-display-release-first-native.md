# Native84 display release and reconnect validation

Audience: For LLMs. Assisted-By: LLM. No PR or production-readiness claim.

The experimental kernel completed its first native established-display release
and same-port reconnect tests. After normal HPD-low withdrawal and scanout drain,
the existing releaseDisplay RPC ran exactly once and returned success in about
1.5 ms. The caller published success before releasing the old mux and clearing
its service and watch. A fresh attachment then restored visible 5120×2160 output
at 72 Hz, 10-bit SDR through the same Thunderbolt port.

## Boot and observer prerequisites

Native84 booted once. Its verifier passed with both original Linux boot bundles
restored, stock GRUB selection and all seven macOS read-only guards intact.
Automatic login resumed the original Codex session in a visible Ptyxis window;
process and accessibility metadata establish visibility, not physical presence.

The first OFF-only observer preflight failed before monitor actuation. An
introduced raw-BTF environment override broke bpftrace 0.24.2's named-vmlinux
lookup. Removing that override restored normal live-kernel discovery, while
retaining exact kernel and BTF hash checks. A fresh five-second preflight then
compiled and attached its 32 typed functions, produced the required readiness
and closure records, and exited with empty diagnostics and no reported loss.
All 47 required graph functions were available. The failed attempt is preserved.
No tracing permission, kernel protection or driver setting was weakened.

## Initial video, release ordering and reconnect

The initial attachment accepted HBR3 with four lanes, with matching driver rate
and lane replies. Native EDID contained 384 bytes with valid checksums. The first
external DCP mode was 5120×2160 at 72 Hz, 10-bit SDR, with good cached link status.
An unedited camera frame confirms desktop output. The record contains 698
contiguous frame sequence numbers, including two zero-byte camera error buffers;
every nonempty payload had JPEG boundaries. This is not a continuous pixel-quality
assessment. HDR metadata was absent; this is an SDR control result.

A separate OFF capture observed normal HPD-low withdrawal. Two early owner-release
attempts returned EBUSY while scanout was draining. The later attempt called
releaseDisplay once for that source and claim. Its return hook reported result 0
while the watch still showed EINPROGRESS; that hook precedes the caller's sticky
publication. The subsequent route-release entry showed attempted=true and stored
result 0. Route release returned 0 before the owner transition returned 0 with
service, watch, retirement marker and port cleared. USB4 disappeared and the
internal panel stayed active. Typed diagnostics were empty, reported graph loss
was zero, and owned capture processes and trace state closed cleanly.

The original automatic summary incorrectly expected a zero claim cookie and
therefore left two drain arrays empty. Source review and an independent review
of the closed record corrected that interpretation without changing the raw
capture or summary. The cookie is deliberately retained as a monotonic claim
watermark. Release uses the matching old nonzero cookie, releases the mux,
clears the service and retirement marker, and unpublishes/unwatches the old watch.
The retained cookie does not represent an owned route.

A new same-port ON capture succeeded with a new source and claim. It restored the
same 72 Hz SDR mode, native EDID and HBR3 four-lane driver replies. An unedited
camera frame confirms picture; all 698 frame sequence numbers were contiguous,
with no zero-byte frames or malformed nonempty JPEG boundaries. All children
returned 0, trace cleanup completed and reported graph loss stayed zero. No HDR
setter, profile edit, EDID override, reboot or timing pulse was used.

## Remaining checks

This supports synchronous RPC completion in this observed native case. It does
not qualify every closing callback, other monitors, sleep/resume or cross-port
recovery. The decisive next comparison is moving the powered-off LG from the
front-left port to rear-left, which failed on native83. That requires a physical
cable action under fresh tracing. The working display remains on while that test
is prepared. The current implementation is experimental.

Kernel source: 805fd8e916a1a5abaca26e4a711c3786083dd4d2.


## Read-only HDR and sleep follow-up

Mutter currently selects external color mode 0 while advertising modes 0, 2 and
1. The cached native EDID still advertises PQ/ST2084 and BT.2020, and the kernel
still exposes HDR metadata and colorspace properties. Neither saved LG profile
exactly matches the current native monitor identity; the system HDR profile
only differs in its serial identity. Preferred 72 Hz SDR is therefore consistent
with compositor policy. The exact internal configuration origin was not traced.
The older native83 HDR control followed an explicit temporary color-mode-1
request. No HDR setter or saved-profile change occurred in this follow-up.
Preserve SDR for the port comparison, then use a fresh temporary compositor
request to test HDR without editing EDID or monitor profiles.

The source-only PM audit separates active Apple s2idle from generic Thunderbolt
suspend. The active Apple path retains its routers, PHY, tunnel and source while
freezing/thawing the control channel. The new display-release call runs only
when an old owner actually retires; a retained route need not release on wake.
Same-port unplug/reconnect success therefore does not resolve the earlier
both-displays-fail-wake symptom. A future single sleep control needs actual PM,
CRTC, source/claim and AFK progress evidence plus both-display wake verification;
a PM callback returning 0 alone is insufficient. No sleep or reset was attempted.

The cross-port OFF/move observer is reviewed and staged but has not run. It waits
for an actual fresh owner-ready reply, establishes new tracing before its one
OFF, verifies retirement, and opens a bounded cable-move window. The old ready
messages and automatic session startup supply no reply or presence evidence.
The working LG stays on while awaiting that physical step. A separate queued
left-back ON requires a timely actual move acknowledgement and clean observer
closure. No ON, move or cross-port recovery is implied by staged source files.
