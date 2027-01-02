# Native85 service dispatch: first attachment and HDR

Audience: For LLMs. Assisted-By: LLM.

The private native85 kernel, built from
`3378ee0e9c21ea0933da3624884292a71c22bb87`, completed its first direct USB4
display attachment and a separate normal temporary desktop HDR request. This
is functional evidence for the experimental service dispatch change, not a
general monitor-compatibility or upstream-readiness claim. The existing
provenance hold remains in force; no excluded input was used to qualify this
work.

The new boot matched build85, saved kernel notes and BTF. Its one-use boot
restorer consumed the matching arm, restored the original Linux boot bundles,
and left stock GRUB with no next entry. Rollback and all seven Apple read-only
guards passed. The same visible terminal session resumed automatically; this
does not establish physical owner presence. No repeat reboot was performed.

The initial OFF-only observer qualification freshly compiled and attached all
34 required typed functions, including the two service dispatch boundaries.
It closed with five readiness records, four lifetime heartbeats, one scope and
one end record, empty diagnostics and no reported loss. All 47 required graph
functions were available; the typed/graph union is52. This preflight did not
operate the relay or camera.

## First attachment

One monitor ON followed actual typed, graph and camera readiness. The service
claim entered with both native callback counts zero and changed only the
accepted output's sticky dispatch tag. All22 DPTX callback/reply pairs matched
the current source and claim and returned successfully through the restricted
tunnel callback implementation. Native contention and lease draining were not
exercised by this case.

Source preparation accepted8100 Mb/s per lane and four lanes. The same claim
then accepted DPTX SET_LINK_RATE wire30 and SET_ACTIVE_LANE_COUNT4. This
establishes accepted software HBR3x4 configuration. The only direct LINK
snapshot was transitional30/0 before SET4; it is retained rather than treated
as a final lane-count observation or proof of physical convergence.

The first selected and cached mode was5120x2160 at71.9977Hz, RGB10 SDR. Native
EDID was384 bytes with two extensions and three valid checksums. The camera
showed an actual picture. All three capture children returned0; the one relay
action had no retry, cleanup was complete and all48 final graph loss fields
were0. The camera stream contained701 contiguous buffer sequence numbers,
including nine empty buffers. Those gaps are preserved and exclude a claim
of uninterrupted optical stability.

## Separate temporary HDR request

The desktop's normal ApplyMonitorsConfig API was called once with method1
(temporary), preserving the current timing, internal display and layout while
selecting external colour mode1. The request returned0. The driver selected
the same72Hz timing with10-bit RGB and PQ; cached metadata reported PQ and
BT.2020. An original camera frame visibly shows the monitor's HDR badge and
the picture. The capture closed cleanly with no retry or reported graph loss.

The HDR camera stream had383 contiguous buffer sequence numbers and nine
empty buffers. Early frames show the temporary modeset blackout, followed by
picture and the HDR badge. This was a short functional check, not a stability
qualification. There was no EDID override, saved-profile edit, forced clock,
manual driver RPC or change to max_refresh30. No new source preparation was
expected for this colour-only change on the existing attachment.

## Limits and next steps

USB4 stayed on the expected direct host with20Gb/s x2 in each direction. The
captured PCI root bridge reported that its downstream link did not come up;
the reason remains unresolved. DP video success does not qualify PCIe
tunneling, and the selected zero error IRQ counters do not establish that the
whole machine is error-free.

The disconnect and warm-reconnect results below extend this first-attachment
control. The next source change addresses cancellation of an unpublished
tunnel reservation. Clearing isolation after a real tunnel claim remains
unsupported. Other displays, dock chains, native coexistence and broader
suspend/resume compatibility remain open.

No PR, default-policy change, human-review claim or DCO statement is made.
Original private logs, camera data, failed attempts and prior boot records
remain preserved; none are embedded in this document.

## Completed retirement and warm reattachment

A separate one-OFF case verified its current owner from a fresh post-readiness
frame snapshot correlated with the submitted-frame event. The passive frame
arrived without needing the ordinary-window fallback. The extended observer
freshly attached35 typed functions, including the existing frame metadata
bridge; this did not reuse a BPF object or an old field offset.

Exactly one releaseDisplay request returned0 in1.378ms. Its stored result
became0 before successful route release and owner clearing. Six entry/return
spans matched; two earlier owner-busy retries issued no extra release request.
The source, service, watch, retiring claim and route cleared while the old
cookie remained the monotonic watermark. USB4 disappeared, PCI returned to
its original five-function topology, external scanout stopped and the internal
display stayed active. Trace closure and all reported loss checks passed.

A new one-ON case then observed the sticky dispatch tag still set before the
new claim, with both native callback counts0. A fresh source and claim were
assigned; all22 current DPTX callback pairs succeeded. HBR3 and four lanes
were accepted again, and the first mode returned automatically as72Hz RGB10
PQ/BT.2020, without another Mutter Apply request. Native EDID and its three
checksums remained valid. An original camera frame shows picture and the HDR
badge. Its699 contiguous camera buffers include two empty buffers, retained
as gaps. This is a bounded warm-reconnect result, not prolonged stability or
native-role handback coverage.

## Broader diagnostic baseline

The filtered capture stream is not the complete kernel journal. A bounded
full-journal review retained13 diagnostic records covering PHY pipe-handler
locking, CIO command timeouts, PCI link/resource assignment, DCP clock/PMU
messages and USB power-management notices. All13 selected messages and their
repeat counts also occur in both the admitted84 rear-port control and the
first85 attachment. PHY/CIO diagnostics precede claim and DP activation in
all three cases. This is evidence that they predate the85 dispatcher change,
not a proof that they are harmless or cannot affect another display.

PCI message receipt order relative to DP completion differs in the warm case;
that concurrent ordering difference is preserved. The first85 capture also
contains an additional display-clock factor fallback notice. No causal fix,
whole-kernel error-free claim or physical timing-accuracy result follows from
the comparison. Existing log traces were used; no Apple binary or disassembly
was inspected.

The next independent source change is documented in
[Cancel unpublished DPTX reservations](native86-unpublished-reservation.md).
