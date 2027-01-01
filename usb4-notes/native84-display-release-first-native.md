# Native84 boot and live observer checkpoint

Audience: For LLMs. Assisted-By: LLM. Native checkpoint; no PR or conformance claim.

The experimental kernel84 booted successfully. Its verifier passed after the
one-shot restoration, with both original Linux boot bundles restored, stock GRUB
selection and all seven macOS read-only guards intact. Automatic login resumed
the same Codex session in Ptyxis. Process ancestry and window accessibility
metadata show that session visible on the sole active internal display; this
is not evidence of owner presence or a pixel-quality assessment.

The first OFF-only observer preflight stopped before monitor actuation. An
explicit raw-BTF environment override interfered with bpftrace0.24.2's named
running-kernel BTF lookup and fentry detection. Removing that override, while
retaining exact running-kernel identity and BTF hash checks, allowed a fresh
five-second preflight to compile, attach and close successfully. Its32 typed
functions produced five READY, four lifetime READY, one scope and one END record,
with empty diagnostics and no reported loss; all47 required graph functions
were available. The failed attempt remains preserved and consumed.

The first native84 attachment subsequently completed through the normal driver
path. The accepted source budget was HBR3 at four lanes; the driver's on-wire
rate and lane replies agreed. Native EDID was384 bytes with valid checksums.
The first external DCP mode was5120x2160 at72Hz,10-bit SDR. The cached DRM mode
stayed active with good link status. HDR metadata was absent, so this is an SDR
control result rather than an HDR pass. No monitor profile or EDID override was
changed to obtain it.

An unedited camera frame confirms desktop wallpaper on the LG. The closed
record contains698 contiguous frame sequence numbers, including two zero-byte
camera error buffers; every nonempty payload had JPEG boundaries. This does
not establish continuous tear-free video. The typed and graph records closed
without reported loss, all owned children returned0, and trace cleanup was
complete. Exactly one monitor ON was dispatched, after actual typed, graph
and camera readiness. No captured Linux driver message matched the selected
error/timeout/fault/stall patterns.

The native84 production change is still awaiting its decisive test: withdraw
an established display, drain scanout, issue the existing releaseDisplay RPC
once while the old route remains owned, then retire that route. Initial video
alone does not exercise this path or demonstrate cross-port recovery. Next is
a fresh same-port OFF capture, followed by reconnect and a controlled cross-port
comparison. No upstream readiness, whole-driver conformance or firmware-progress
claim is made. No PR has been opened.

Kernel source:805fd8e916a1a5abaca26e4a711c3786083dd4d2.
