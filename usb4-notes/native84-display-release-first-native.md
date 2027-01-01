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
