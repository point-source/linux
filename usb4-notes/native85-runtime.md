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

Next is one fresh guarded disconnect followed by a separate reconnect to
check sticky dispatch across owner retirement and reuse. An independent
source review is also preparing a bounded improvement for cancellation of an
unpublished tunnel reservation. Clearing isolation after a real tunnel claim
is a different problem and remains unsupported. Other displays, dock chains,
native coexistence and broader suspend/resume compatibility remain open.

No PR, default-policy change, human-review claim or DCO statement is made.
Original private logs, camera data, failed attempts and prior boot records
remain preserved; none are embedded in this document.
