# For Humans — DisplayPort over USB4 on Apple CIO4, 22 December 2026

## Decisions

1. **Check the first USB4 link's clock handshake before changing display policy.**
   After a failed direct startup, the host counted thousands of timing
   requests and zero responses sent. The device counted as many missed
   replies as requests. On one direct path, the timing replies, clock
   corrections and visible output all tracked the change in initialization
   across [three starts on the same kernel](#same-boot-confirmation-with-the-new-sequence-restored).
2. **Distinguish failure to start, failure to resume scanout, and loss of
   picture during active traffic.** The stable low rate after two startups
   agrees within 6 packets/s with a prediction from the DP idle pattern
   and USB4 clock packet cadence. Another display went dark with millions
   of packets/s still arriving. A single timeout or retry policy cannot
   distinguish these states.
3. **Fix color eligibility before ranking.** A host replay of the driver
   proves that a timing can select an excluded color. The real recorded
   modes had empty exclusion lists. This is a separate interoperability
   issue.
4. **Audit teardown independently.** The manager drives HPD low while DP
   paths are still set up. USB4 explicitly warns about this ordering.
   Keep changes to generic Thunderbolt code separate from Apple integration.

No display identifier, fixed link rate, delay or callback signature should
select production behavior. This is an engineering review, not a compliance
certification or a patch to the running kernel.

## Scope and evidence

The source baseline is the build 30 lab tree. The generic
manager comparison is the Gravity WIP-based lab snapshot (54cba40166d5).
The existing [lab records and startup cohort](dp-tunnel-selection.md)
describe builds with different policy and diagnostics. Line references
below are for build 30. File names refer to drivers/thunderbolt unless
qualified. The public lab branch and installed kernel differ.

* VESA DisplayPort Standard 2.0, 26 June 2019, supplied copy, provenance
  unverified. Use the 8b/10b SST rules. The edition also describes UHBR,
  MST and Panel Replay, none of which is assumed here. Check the final
  negotiated revision and errata before treating a difference as a
  conformance finding.
* [USB4 Specification v2.0](https://www.usb.org/document-library/usb4r-specification-v20),
  November 2025 text, and its USB4 Connection Manager Guide 2.0 (CMG).
  The guide describes a manager implementation. The base specification
  defines adapter behavior. Use chapter 13 for Thunderbolt 3 compatibility.
  Check version gates per hop, especially for older DP adapters.
* Evidence classes below separate live counter deltas, earlier snapshots,
  source inspection, offline tests and proposed tests. No firmware
  implementation is inferred from disassembly. No packet contents were
  obtained from a DP protocol analyzer.

### Which component can answer which question?

DP §5.14 describes two DP links across a bridge. In the observed route
the display controller (DCP) drives a host DP IN receiver, USB4 transports
Main and two AUX directions, and DP OUT regenerates DP to the downstream
receiver. A dock can add router hops and a DP branch. Linux manages the
route, resources and the DRM state. DCP and the adapters own much of
the low-level protocol. The optional tunneling DPCD block at 0xe0000
is a discovery mechanism. It is insufficient to establish end-to-end
training or stream health.

| Boundary | Evidence required for acceptance | What was actually available |
| --- | --- | --- |
| USB4 physical and time | Lane state plus a completed time exchange on **each** hop | Direct Gen 3 ×2 in each direction. Missing first-hop replies after failure |
| DP tunnel | Allocated resource, three active paths, compatible endpoints and rate budget | Native USB4, DP IN 5 to DP OUT 13, HBR3 ×4 accounting, PCIe authorization off |
| DP links | Trained lanes and alignment on both sides, post-training status | Capability completion, callback history and controller report. No complete DPCD transaction trace |
| DRM and DCP | Current sink identity, valid mode, successful commits and progressing flips in the same connection generation | First modeset completed. After a second assertion no new selection, link status BAD, no cached EDID blob and a flip timeout |
| Pixels | Sustained stream traffic and an optical change matched to the rendered frames | Later dark camera sample on direct USB4. Earlier confirmed dark interval on a different path with active traffic |

## 1. A measurable time synchronization failure

USB4 §§7.1 and 7.3.1.1, Figure 7-8 and Table 8-11 distinguish the
requester from the responder. On a Gen 3 intra-domain bidirectional
HiFi link, the downstream router's upstream-facing port (UFP) initiates
a delay request. The host's downstream-facing port (DFP) returns a
delay response and then a follow-up packet. The host does **not** need a
nonzero request interval to respond. The ordered sets (TSNOS) and
follow-up packets have separate counters.

The observed intervals were 0 on the root and 16 µs on its peer.
Both ports had unidirectional mode and Disable Time Sync (DTS) clear.
There was no enhanced mode or CLx in this test. The window and filter
settings were consistent with HiFi. A 16 µs request period predicts
62,500 requests/s. With one reader, discard the first read on each
side. Sum the remaining read-clear counters independently.

| Six intervals per end, about 50 ms | Host DFP | Device UFP |
| --- | ---: | ---: |
| Received TSNOS | 3,147 | 0 |
| Transmitted TSNOS | 0 | 3,160 |
| Time packets sent or received | 0 | 0 |
| Missed responses | 0 | 3,160 |
| Missed follow-ups or bad packets | 0 | 0 |

All six short intervals had incoming requests at the host and no
transmissions there. No short counter saturated. Read windows differ
slightly between ends and fields. The 13-count difference is **not** a
loss estimate. A second series of three longer intervals gave 50,546
host receives and 50,575 peer sends in about 809 ms. Host transmit
and peer receive remained zero. All three missed-response readings saturated on
the peer, so their combined lower bound is 3,069. A missing response
can prevent the subsequent follow-up wait from starting.

On 85 later host–device–host triplets with grouped router reads, the
device correction fields and last timestamp remained zero while local
time advanced. USB4 §§7.1.2 and 7.4.1, equation 7-13 and Table 8-5
distinguish local time from corrected host time. The model uses signed
time and fractional frequency offsets and a reference timestamp. A
previous 210-triplet series estimated about 2.1 ppm relative local
drift. Raw drift alone cannot demonstrate loss of synchronization.
Management reads cannot certify nanosecond accuracy.

**Historical control.** In an earlier two-hop Thunderbolt 3 dock
snapshot the host received TSNOS and transmitted none. The dock port
facing the host only transmitted and its missed-response field was
saturated. On the next hop both ports reported TSNOS in both directions,
the dock reported transmitting time packets, and the display reported
receiving them. The display also had nonzero correction and timestamp
fields. Its miss counter was saturated too. This corroborates the
directional difference, subject to legacy counter semantics. The
snapshot has no bounded interval and cannot establish clock lock.
The older root interval was 1,000 µs. Simply restoring that interval
has little evidentiary support. Available reference configuration traces
show control writes, without matching paired handshake counts.

### Why the DP stream could care

USB4 §10.6 uses host-time measurement windows to match the regenerated
DP link symbol clock to the input. The DP sink derives the pixel clock
using the stream timing ratio. DP clock packets on Main and the per-hop
TMU handshake are different mechanisms. The former can be counted in
aggregate even when alignment of the latter is unknown. The 10 ppm
over 100 ms limit in §10.6.2.1 applies to variation of the reported
window count. Comparing a raw pair of local clocks with that limit
would be invalid. The current capture shows neither window contents
nor output PLL error. A timing dependency is plausible, causality open.

A direct test for a DP analyzer is the Mvid/Nvid ratio (DP §2.2.3).
With HBR3 and the measured timing requests the nominal ratios are
341.800 / 810 = 0.421975 at 30 Hz and 849.250 / 810 = 1.048457
at 72 Hz. In asynchronous mode, Nvid of 32,768 would imply average
Mvid of about 13,827.3 or 34,355.8 respectively. Individual samples
may vary. Compare the measured ratio and clock stability at each end.
Changing only RGB depth at fixed timing and link rate changes packing,
not this ratio. Distinguish a changing source ratio, a wrong recreated
symbol clock and correct clocks with an underrun. None is observable
in a simple link-rate callback.

### Where to look first

* In tb.c, tb_apple_dp_tmu(), tb_enable_clx() and the TMU setup path
  special-case only the first native USB4 hop. The host LowRes source
  is stopped and an already-configured mode can short-circuit setup.
  A software mode match does not verify the responder. Legacy routes
  take a different path, including the time-posting decision.
* CMG §§7.4.3 and 7.4.3.4.1 describe initially inhibiting both ports,
  posting local time and enabling the upstream router's responder before
  the downstream requester in HiFi-Bi. In tmu.c,
  tb_switch_tmu_disable() returns early for an already-off switch.
  tb_switch_tmu_enable_bidirectional() programs the interval then
  enables the child UFP before the parent DFP. This order also appears
  in the WIP-based tree. Check actual entry DTS values and writes first.
  If both already start clear, swapping two redundant writes may do
  nothing. A logged firmware configuration message is insufficient.
* The latest path activation began about 317 ms after the HiFi mode
  announcement, beyond the guide's 50 ms convergence allowance.
  A longer fixed wait has no support from these steady-state failures.
  Do not pulse DTS on an active route. Test initial setup only after
  recording a working and a failing control if possible.

## 2. Predict the traffic before interpreting a black screen

For conventional progressive uncompressed SST with no Panel Replay,
DP §§2.2.1.2 and 5.1.2 give a no-video blank start every 8,192 link
symbol clocks. The periodic scrambler reset is part of that cadence.
USB4 Table 10-5 and §§10.5.1.3, 10.6.1.1, 10.6.1.3 and 10.6.2 give
one blank-start packet for the lanes together and one clock packet
per 2²¹ ns measurement window during steady clock operation.

* HBR3 gives 810,000,000 / 8,192 = 98,876.953 blank starts/s.
* 1,000,000,000 / 2²¹ = 476.837 clock packets/s.
* Predicted steady idle is **99,353.790 packets/s** at nominal rate
  without other traffic. Multiplying by four would count lanes twice.
* For video, even granting the entire 256-byte maximum payload (USB4
  §5.1.2) to pixels, 5120 × 2160 × 30 × 30 / (8 × 256) requires at
  least **4,860,000 packets/s** long term for the selected RGB10 stream.
  This bound is inapplicable to DSC, replay, other encodings or a
  counter shared with another stream.

Use the *ingress* path counter at the downstream router. In this lab
tunnel.c and path.c assign counter 2 to Main and counter 1 to forward
AUX. Validate actual path mapping every generation. USB4 §§8.2.2.1
and 8.2.4, Table 8-24 define packets versus bytes (ADP_CS_1 bit 21),
a 64-bit received count and a separate insufficient-buffer drop count.
Packet mode was verified on the current attachment and assumed in
the previous replay. The short replays use low words with no apparent
reset or wrap. Prefer coherent full-width counts. A zero drop field
covers only the specified drop mechanism.

| Direct USB4 attachment | Early Main packets/s | Later duration | Later packets/s | Bounds from read times |
| --- | ---: | ---: | ---: | ---: |
| Previous | 5,187,703 | 14.456 s | 99,353.693 | 99,348.209–99,359.177 |
| Current | 5,185,712 | 14.676 s | 99,353.571 | 99,348.074–99,359.069 |

Both late windows start at least half a second after the second DCP
hotplug assertion. Both contain the prediction. In the windows that
straddle that assertion the model overpredicts by roughly 5,100
packets, about 51–52 ms worth of idle. This is an equivalent count
difference. Timing uncertainty, rate change or interruption could
contribute. No individual packet loss or exact gap is inferred.

On the current attachment 1,050 much later samples over 209.782 s
showed no Main or AUX progress. Both counters were also unchanged
across a subsequent 252 s observation, with no reported buffer drops.
Record **active-compatible**, **idle-compatible**, **stalled counter**
and **unknown** separately. Packet counts cannot identify packet types
or guarantee that a receiver displayed any pixels. A disconnected or
reallocated counter can mimic a stall.

On the earlier direct Thunderbolt 3 display, a camera-confirmed 3.604 s
dark interval still had roughly 5.24–5.26 million packets/s on Main.
Do not use the low-rate startup explanation for that later symptom.
A single-line artifact also needs a different optical test from a
whole-screen blackout. A rolling-shutter camera can introduce bands.
Correlate with a line-numbered pattern, render checks and receiver
status before attributing such defects to timing or transport.

## 3. Discovery, training and loss of link

### Do not equate receiver discovery with link training

USB4 §10.4.6.2 describes the DP IN adapter observing a receiver capability
read and updating DP_COMMON_CAP. In the current test the read completed
about 5 ms after the software hotplug request. The DCP assertion was
about 1.64 s after the request. Neither the completion bit nor 25,920
Mb/s accounting demonstrates completed training. Keep these records
distinct for each generation.

| State | Source review | Required distinction |
| --- | --- | --- |
| Route | apple.c, apple_dp_port() and apple_dp_link(), around 679–741 | Powered, owned path and enabled AUX/video are good guards. Port 5 and HopID 9 are lab topology assumptions. Resolve the controller wiring and manager-owned tunnel at runtime |
| Limits | tunnel.c, tb_dp_bandwidth() and negotiation. apple_dp_link() accepts only HBR2 or HBR3 ×4 from the remote field | Distinguish source limit, path ceiling, receiver limit, common capability and current trained tuple. A legitimate reduction can fail the diagnostic equality check |
| Callbacks | drivers/gpu/drm/apple/dptxep.c, lines 275, 311, 349, 421 and 458. drivers/phy/apple/atc.c around 3918 | The experimental bypass can update cached rate and lane state without physical validation. Return success only for supported transitions. Keep last requested, accepted and physically verified state separate |
| Link | DCP and adapter controlled | A second request for the same rate can be a training retry or a reconfiguration. Do not remove it or force a lower rate without status evidence |

The compact callback maximum reply 0x82 also occurred on the reference
system. Its format is private. It is unsafe to interpret that byte as
a raw DPCD LINK_BW_SET value. The later request 0x1e is consistent
with HBR3. A zero active-lane callback may describe an intermediate
quiescent state. It is not proof of a zero-lane AUX write.

One concrete error-path mismatch is that set_link_rate logs an
unsupported code, substitutes zero, and returns a successful retcode.
The invalid lane-count path returns an error. Test the protocol reply
and state independently for rejected requests, a legitimate zero
request and PHY failure before changing callback behavior. Preserve
the wider-lane, lower-rate option required for applicable detachable
connections by DP §5.1.2. The manager already enumerates such pairs
in tb_dp_reduce_bandwidth(). The bring-up guard only covers a subset.

For the observed 8b/10b non-LTTPR path, USB4 §10.4.10.2 combines
training results from two links. In particular DP IN checks local
success, a matching lane/rate reply from DP OUT, and at least nine
DP clock packets sent after receiving clock recovery status. A
timer cannot establish those facts. Transparent and non-transparent
repeater handling must be distinguished. For a Thunderbolt 3 route
use §§13.8.1, 13.8.2 and 13.8.6, including the separate lost-connection
message and adapter shutdown on link loss.

### What a decisive DP transaction trace would contain

For the controller that owns AUX, compare DP §§2.12, 3.5.1.2 and
5.1.2 with the following. Avoid a second software AUX master. Trace
requests **and replies**, including DEFER, NACK and timeout results.

1. Read receiver capabilities at 0x000–0x00f and applicable fields
   through 0x0ff, follow the extended
   capability indication at 0x00e bit 7 and consult the extended block
   when present. Capture branch/sink count, EDID or DisplayID, repeater
   mode, coding, supported rates, lane count, framing, spread and
   training patterns. Re-evaluate on capability or topology changes.
2. Record the selected bandwidth and lane count at 0x100–0x101,
   training pattern at 0x102 and per-lane settings at 0x103–0x106.
   For HBR3 verify TPS1 clock recovery and TPS4 equalization support
   and use. Respect revision-specific TRAINING_AUX_RD_INTERVAL
   semantics. For the 1.4 table in this
   copy use a 100 µs minimum for recovery and 400 µs or encoded
   4, 8, 12 or 16 ms intervals for equalization. A host
   callback interval is not a measurement of these wire timings.
3. Match lane adjustment requests at 0x206–0x207 to drive changes.
   Verify CR_DONE, CHANNEL_EQ_DONE and SYMBOL_LOCKED on **every
   active lane** at 0x202–0x203, alignment at 0x204 and receiver
   status at 0x205, including applicable regeneration and stream
   status bits. Record the corresponding ESI values when used.
   Record the transition out of training, including scrambling.
   Read-clear error counters need one owner and bounded windows.
4. On loss of lock, verify recovery follows status, capability and
   bandwidth. A reduced tuple must trigger a fresh mode feasibility
   check. Do not assume the old pixels still fit. On a timing change
   DP §5.1.3.1 requires at least five idle patterns before new MSA
   for this external SST case. If symbols stop, verify retraining.
5. On wake, DP §5.1.2 permits the no-AUX shortcut only under the
   specified conditions including continuous HPD apart from IRQ,
   advertised support at 0x003 bit 6 and the same bandwidth for the
   fast sequence. Even that sequence includes training patterns.
   Invalidate saved training on tunnel replacement, lost continuity
   or a changed sink. A fast wake is useful only with a valid stream.

### HPD, interrupts and DRM recovery are different stages

DP §§2.12.4.4, 3.5.1.3 and 5.1.4 specify a typical 0.5–1 ms IRQ low
pulse, recognized above 250 µs and below 2 ms. The source begins
the link/sink status AUX read (0x200–0x205 or 0x2002–0x200f)
within 100 ms of the **rising edge**. A longer disconnect followed
by a plug follows a separate sequence with no equivalent 100 ms
deadline. Check status, refresh capabilities as required and train.
A changed branch or sink must invalidate stale identity and modes.

USB4 §§10.4.3.3–5 describe transport of IRQ, its training-related delay
and adapter propagation. Table 10-9 gives 90 µs at each adapter for
IRQ forwarding at its specified measurement boundaries. This is
separate from the source response deadline. A Linux log time, a sticky
DP IN bit or a change in AUX packet count cannot time that interval.
Map adapter IRQ to DCP notification and its actual status transaction
before adding any event forwarding or acknowledgement.

The existing dcp.c Type-C worker takes HPD and IRQ from a DP
Alternate Mode status, and dptxep.c contains separate level and IRQ
calls. A USB4 DP adapter is a different event producer. Audit whether
the hardware or firmware already delivers that IRQ before considering
a single owner in Linux. Replaying both paths could duplicate an event.

On the current attachment, 36 input reads returned zero, followed by
100 reads of value 2 across both notifications. A later 1,050 reads
also returned 2. The transition bracket spanned about 37 ms before to
13 ms after the first DCP assertion. There is no decoded interrupt
cause or pulse width. No event was cleared or forwarded after setup.

The first selection was 5120 × 2160 at 30.000 Hz SDR RGB10. The
30 Hz test limit was in force. The interface terminated 1.003 s after
the second authentication service announcement. Service timing alone
does not implicate content protection. Hotplug returned 2.259 s after
termination. Both callback and DRM worker saw the disconnect and
reconnect. The repeated lane-down and same-rate request again match
the earlier startup association (34/34 early terminations with an
extra rate request versus 47/47 five-second survivors without one
among paired records). Those observations share connections and do
not distinguish a cause from a response.

In drivers/gpu/drm/apple/iomfb.c, dcp_host_on_hotplug() can ignore
in-modeset transitions outside resume. dcp_hotplug() can invalidate
the EDID and mark the link BAD. Here both edges arrived, yet no
second selection completed. The desktop retained the timing and
the connector still reported connected and enabled. Later the camera
recorded 182 dark samples in about six seconds after warm-up. There
was no synchronized optical record for the first selection.

**Action.** Preserve the latest hotplug generation through a commit,
invalidate stale completions and check the bad-link notification,
mode enumeration and userspace modeset response together. A failed
commit needs a bounded recovery path with error reporting. Preserve
BAD until a real corrective modeset. Never treat connected plus
enabled, a cached refresh value or an elapsed delay as success.

## 4. Color, metadata and transport capacity

### A software defect reproducible without a display

In drivers/gpu/drm/apple/parser.c, parse_color_modes() selects the
highest score within several categories. parse_mode() then checks
UnsafeColorElementIDs and DSCRequiredColorElementIDs **only on the
selected SDR RGB8 override**. The ordinary SDR, HDR10 and general
fallback can still reference excluded IDs. Rejecting a winner after
ranking can also lose a lower-scored valid alternative. The fallback
to the overall best color can cross the requested transfer function.

I compiled the build 30 parser functions in a host harness with kernel
dependencies stubbed, round-tripped a cached timing dictionary and
replayed synthetic variants under the undefined-behavior sanitizer.
No modified inputs went to the controller.

| Test | Result |
| --- | --- |
| Recorded table | All 12 real timings reproduced. Exclusions were empty. Each HDR selection advertised Type 1 in the table |
| Current policy, 19 directed variants | Excluded default and PQ selections can survive, the RGB8 override can lose a valid second choice, and a PQ entry survived an empty metadata-type list |
| Offline candidate | All 12 original choices unchanged. Passed 30 directed cases and 1,024 combinations of independent unsafe and compression-required flags on five candidates |

The candidate is deliberately limited to an uncompressed external route
with the observed dictionary schema. It defers selection until all keys
are available, rejects out-of-range IDs, applies both lists **before**
ranking, checks per-color Type 1 support for HDR and requires a physical
SDR choice for SDR. It is a policy test. It cannot demonstrate wire
compliance. A real fix must preserve the separate virtual bootstrap,
handle documented schema variants, parse lists once with bounds, allow
a validated DSC route and keep internal-panel behavior unchanged.
Reject an unsupported combination at atomic check instead of silently
changing the requested color space.

### A second replay found timing identity loss

The parser constructs DRM timings from dimensions and rates without
representing the supplied interlace or sync polarity fields. In
iomfb.c, lookup_mode() takes the first timing and clock match.
drm_mode_match_clock() compares integer picosecond periods. This
matters if a connector offers several closely related timings.

I compiled the actual parser, lookup and DRM comparators together.
The 12 original lookups were unambiguous and progressive. Synthetic
pairs varying just interlace, H polarity or V polarity resolved to
the first entry in both orders. A fourth pair at 849,250 and 849,273
kHz with otherwise identical timings also chose the first entry in
either order. Both convert to the same integer period. These are
controlled collision cases, not a finding that the real display sent
either conflicting pair.

Validate the field semantics, represent supported flags in DRM and
reject unsupported interlaced cases. Prefer an exact timing and
qualified color match, keep a stable controller timing identity for
the atomic state, and allow a compatibility match only when unambiguous.
Check the resulting MSA timing and field signaling (DP §§2.2.4.1–2).
A correct controller timing ID may still generate correct wire flags
even when Linux has discarded part of the description.

### What to verify on the wire

* The current selection was SDR with the controller's BT.2020 RGB
  colorimetry, full range and 10 bits/component. DP §§2.2.4.3 and
  2.2.5.6 require VSC signaling for BT.2020 **even in SDR**. Check
  DPCD 0x2210 bit 3 and sink format support in EDID/DisplayID.
  Inspect MSA MISC1 bit 6, VSC revision/length and DB16–18 per
  Table 2-117. For that full-range RGB10 combination the predicted
  DB16 and DB17 are 0x06 and 0x02. Check content type separately.
  A missing DRM EDID blob does not prove DCP never read the sink.
* The cached native timing table exposes 8 and 10 bpc RGB. Its
  selected RGB8 uses default RGB while RGB10 uses BT.2020. Refusing
  to claim a depth-only comparison is correct. A future test should
  search all eligible same-gamut, same-range pairs and record the
  actual chosen IDs. There was no native RGB12 option in that table.
* apple_drv.c around 602 gates HDR on a lab parameter, board and
  controller name. iomfb.c around 1052–1111 and 1193–1302 obtains
  identity when possible, validates Type 1, PQ, BT.2020 RGB and a
  matching timing, and selects a DCP color ID. I found no path there
  carrying the requested mastering values to the transmitter.
  Test two metadata blobs with the same mode and distinct primaries,
  mastering luminance, MaxCLL and MaxFALL. Verify the resulting
  Dynamic Range and Mastering InfoFrame SDP (DP §2.2.5.12 and the
  applicable CTA-861 definition), then its removal on SDR. A monitor
  reporting HDR only establishes that it recognized an HDR signal.
  Avoid exposing unsupported static metadata or a saved sink override
  as a general connector capability.

### Three different bandwidth calculations

1. For the DP physical link, CMG §6.2.1 Table 6-3 gives 25,920 Mb/s
   for four HBR3 lanes after 8b/10b coding. The observed common
   adapter version field was 4 (USB4 1.0) with maximum DPCD revision
   1.4a and LTTPR unsupported. Do not apply UHBR behavior or assume
   dynamic bandwidth allocation.
2. For the USB4 manager, a 40 Gb/s direction with the Linux 10%
   reserve leaves 36,000 Mb/s. The fixed DP reservation leaves
   10,080 Mb/s. The lab's tb_dp_usb3_budget() trims the additional
   weight of an estimated USB3 allocation when the estimated USB3
   demand still fits. Here a 9,000 Mb/s estimate would otherwise
   count as 13,500. This is a policy choice. Review both directions,
   real USB allocations, separate PCIe reservations, multiple tunnels
   and every shared hop. Keep the guard band and rate reduction.
   Do not make the bypass or a maximum target a default.
3. For an uncompressed stream, use **pixel clock** including blanking
   multiplied by bits per pixel. Check line packing, transfer units, actual
   clock margins and coding features. I compiled the lab tree's
   drm_dp_link_symbol_cycles() and drm_dp_bw_overhead() offline and
   varied SSC/reference margin and FEC independently. All three RGB10
   timings pack exactly 4,800 active data symbols per lane at ×4.
   The following values are calculated Mb/s, rounded to 0.1. The
   last two columns are separate scenarios, not detected flags.

| 5120 × 2160 RGB10 | Pixel MHz | Link budget | Nominal | With 0.6% clock allowance | With FEC only |
| --- | ---: | ---: | ---: | ---: | ---: |
| 30 Hz, HBR3 ×4 | 341.800 | 25,920 | 10,254.0 | 10,315.5 | 10,500.3 |
| 50 Hz, HBR2 ×4 | 574.860 | 17,280 | 17,245.8 | 17,349.3 | 17,660.0 |
| 72 Hz, HBR3 ×4 | 849.250 | 25,920 | 25,477.5 | 25,630.4 | 26,089.4 |

DP §2.2.1.4 gives the transfer-unit packing constraint. At 72 Hz
a nominal 64-symbol unit averages 62.91 valid symbols per lane.
At 50 Hz on HBR2 it is 63.87. The 50 Hz combination fails the
clock-allowance scenario and 72 Hz fails the FEC-only scenario.
Neither calculation is a reason to disable required FEC. Check
blanking and audio/SDP scheduling separately. At 72 Hz RGB12 needs
30,573 Mb/s before these allowances, above HBR3 ×4. Select another
advertised combination or negotiate compression only when supported.

DP §§2.2.1.4.2, 3.5.1.5 and 5.1.7 require a distinct DSC path.
For SST verify sink DSC and FEC capabilities, set FEC_READY before
training, account for about 2.4% FEC overhead, check the negotiated
compressed bpp, slices and padding, send the matching PPS and verify
receiver status. A DSC-required color must never slip into an
uncompressed calculation. MST needs separate per-stream and shared
link accounting.

## 5. Setup and teardown order

CMG §§5.4.3.3–4 describe three paths. Mapping the guide's names to
the driver's directions matters. The DP IN AUX path runs toward the
display (AUX TX) and DP OUT AUX returns toward the host (AUX RX).

| Step | Guide or base rule | Source inspection |
| --- | --- | --- |
| Enable | Main, AUX TX, AUX RX, then enable DP IN before DP OUT | This activation order matches the recorded path order and tb_dp_activate(true) |
| Disable adapters | DP OUT before DP IN | tb_dp_activate(false) clears HPD, clears HopIDs and calls the common enable routine on IN first |
| Remove paths | Main, AUX RX, AUX TX | tb_tunnel_deactivate() uses array order Main, AUX TX, AUX RX |
| Manual HPD | USB4 §10.4.3.5 warns of undefined behavior if HPDC is asserted before tearing down the DP paths | tb_dp_port_hpd_clear() writes ADP_DP_CS_3 bit 9 before either adapter is disabled and before the path teardown loop |

The early HPDC call occurs in both trees. In build 30 see tunnel.c
around 1271–1340 and 2700–2717, and switch.c around 1460–1473.
A software DCP hotplug request is a different operation from writing
the adapter's HPDS bit. The optional manual HPDS experiment was off.

Review a DP-specific unwind that stops pending DPRX work, disables
reachable OUT then IN, tears down paths in the documented directions,
and only then performs any necessary manual clear while the source
and its resource are still valid. Check the existing post-deactivate
callback and resource release order. Do not abort local cleanup when
the remote has disappeared. Cover partial setup, discovered tunnels,
queued work, forced removal, unplug mid-operation and repeated
deactivation. Verify native and legacy version semantics before
altering shared code. This is relevant to reconnects and failed setup
unwind. It cannot explain an initial failure preceding any teardown.

### Docks and fallback policy

* A USB4 hub routing two independent SST tunnels differs from a DP
  MST branch behind a single DP OUT. For the first case validate
  available DP resources, credits and aggregate bandwidth hop by hop.
  For the second case establish which component manages sideband
  traffic. I found no DRM MST topology manager in the Apple display
  driver reviewed here. Firmware behavior remains unverified.
* DP §§5.4–5.6 cover discovery via 0x021, controlled transitions
  through 0x111 while inactive with FEC off, serialized sideband
  transactions and connection-status processing. Test downstream
  plug/unplug without losing the router, remote EDID retrieval,
  payload allocation and reclamation and a bandwidth conflict with a
  second sink. Never infer MST support from two Thunderbolt hops.
* DP §§5.1.1.2–3 distinguish timing and audio discovery. For genuinely
  missing sink data check receiver status and the supported fallback
  formats at 0x020 when ordinary choices fail. Verify audio formats
  independently from display timing. A permanent 30 Hz cap, cached
  HDR profile or arbitrary retry cannot implement this policy.

## 6. Experiments in priority order

| Question | Hold fixed and observe | How the result changes the plan |
| --- | --- | --- |
| Is time sync already broken before DCP starts? | Same port, route, kernel and mode policy. Prime both ends after link setup. Count on both ends before software HPD, at first mode and through any loss. Record entry DTS and actual writes where possible | If already absent, debug initial host responder setup independently of DCP. If initially healthy, find the transition that stops replies |
| Can a lit stream coexist with no replies? | Record full-frame optical response, flips and Main rates in the same windows on successful and failed attachments. Repeat a baseline without counter reads | Healthy pictures with no replies weaken a simple necessary-cause claim. If replies disappear only after failure, investigate shutdown first |
| Does fixing the handshake change pixels? | Only after the baseline, change one initial-setup variable on a test kernel. Keep display timing, route, color and callback behavior constant | Require returned TSNOS and follow-ups, declining misses and advancing correction state first. Compare repeated optical results and later line defects independently. Reject a fix based on a single successful attach |
| Why does the second connection not scan out? | Time-correlate connection generation, receiver status, EDID, link-status event, atomic request, completion and flip | Distinguish missing notification, userspace not issuing a corrective mode, controller rejection and transport failure. Do not fake GOOD |
| Are advertised formats really supported? | Run the parser fixtures, then validate same-color depth pairs, metadata changes, bandwidth limits and alternate sinks | Keep color filtering, HDR transport and link recovery in separate changes. An HDR badge cannot validate content metadata |

Use one observer for read-clear counters. No timing pulses, live
reconfiguration, synthetic input events or duplicate AUX transactions
are required for the baseline. Abort and split the series on a router,
path, power or counter generation change. Keep an optical or commit
failure as a failure even if the link reports full bandwidth.

### Reproducing the arithmetic offline

[dp-sst.py](tools/dp-sst.py) takes monotonic start/end seconds and a
cumulative Main packet count. [usb4-tmu.py](tools/usb4-tmu.py) takes
a side, start/end nanoseconds and the three read-clear TMU adapter
words 4, 5 and 7. It discards the priming sample per side and labels
saturated totals as lower bounds. The inputs have different counter
semantics. Both tools are offline and ship with synthetic tests.
The timing-table replay uses a separate local harness and private
input, which are outside this publication.

```sh
cd usb4-notes/tools
python3 -I test-sst.py
python3 -I test-tmu.py
python3 -I dp-sst.py --lane-mbps 8100 --video 5120 2160 30 30 main.counts
python3 -I usb4-tmu.py timing.counts
```

## Follow-up on the next direct attachment

The first-hop failure **predates manual DP input preparation**. The
connection manager had already brought up the USB4 link and set up
the DP paths. This experiment narrows the onset to an earlier stage
than the display controller request. It does not yet distinguish
initial router setup from path activation.

The manager reported HiFi bidirectional mode 317 ms before DP tunnel
activation. With a single reader of both ports, discard the first
read-clear sample per side. Count only intervals fully inside each
phase. The integration periods at opposite ends are slightly offset.

| Phase | Host requests received | Host responses sent | Peer requests sent | Peer responses received |
| --- | ---: | ---: | ---: | ---: |
| Before initial DP input arm, about 9 ms | 572 | 0 | 594 | 0 |
| Software HPD to first controller assertion | 78,219 | 0 | 78,251 | 0 |
| First mode completion to interface termination | 52,569 | 0 | 52,549 | 0 |
| Second assertion to end of observation | 942,806 | 0 | 942,838 | 0 |

The first short interval recorded 593 missed responses at the peer.
Longer miss counters saturated. Over all 101 intervals per side in
24.45 s, including periods spanning boundaries, the host recorded at
least 1,379,200 requests received. It transmitted zero TSNOS and zero
time packets. The peer received neither. The lower bound accounts
for a saturated request counter during a long wait. These are link
diagnostic counters, not a wire capture.

The controller again selected 5120 × 2160, 30 Hz SDR RGB10. Five
Main counter reads inside the first mode gave 5.199 million packets/s
over 0.839 s. This establishes that active-rate traffic and missing
time responses can coexist. The interface terminated 1.003 s after the
second authentication service announcement. The next hotplug
assertion followed 2.256 s later. No new mode completed. After a
half-second exclusion, 71 reads over 14.671 s averaged 99,353.674
packets/s, consistent with the idle model for a third attachment.
The connector retained BAD link status and a page flip timed out.

The camera was already seeing substantial light before the HPD
request and brightness barely moved during the first mode. It
crossed below 10 on a 0–255 regional mean about 2.04 s after the
second assertion and remained low through the last sample. There
were 702 usable samples after warm-up with a maximum gap of 108 ms.
This is no proof of visible desktop pixels in the first mode or of
absence of short interruptions. No images were retained.

The next discriminating test is to trace existing configuration
transactions from initial enumeration, before any display request.
Check whether either adapter starts with DTS set, whether the host
responder ever transitions to enabled, and when the peer interval
becomes nonzero. Compare the measured ordering with the guide before
testing any change to initialization. A working optical control is
still missing.

## First-hop initialization trace and a controlled experiment

A fresh direct USB4 attach reproduced the failure. A temporary Linux
trace instance observed existing Thunderbolt read and write transactions
through enumeration. The trace reported 3,868 events buffered and
3,868 written. Retain only decoded timing fields. Identify both TMU
capabilities independently on each router. Match returned reads by
route, space, adapter where applicable, offset, length and sequence.
Write timestamps below are submissions. They do not prove hardware
completion.

| Relative time | Manager operation |
| ---: | --- |
| −3.302 s | Set host router interval from zero to 1,000 µs |
| −3.110 ms | Return host interval to zero |
| −0.243 to −0.118 ms | Select bidirectional mode at child and host. Both already reported unidirectional mode off |
| 0 | Set child interval from zero to 16 µs |
| +46 to +86 µs | Read child port DTS as zero |
| +93 µs | Write child DTS zero |
| +139 to +188 µs | Read host port DTS as zero |
| +194 µs | Write host DTS zero |

There was **no observed write inhibiting either port** before starting
the requester. Neither enable write changed the recorded DTS bit.
The host interval did change. Setting that interval to zero stops the
host as an initiator, a different operation from enabling the port
responder. The prior direct reference capture shows host then child
inhibition and host then child enable. That capture used another
display and lacks response counters. The guide is the basis for
testing initial configuration with both ports inhibited.

Before the DP input was armed the host recorded 512 requests and zero
responses sent. The peer sent 510 requests, received zero responses
and counted 511 misses in a slightly different window. Over 24.41 s
the host received at least 1,376,491 requests and sent zero ordered
sets or follow-ups. The first completed mode interval averaged
5.187 million Main packets/s. The interface terminated 1.003 s after
the second authentication service announcement, with no fresh
modeset after the next assertion. Main returned to about 99,354
packets/s and a flip timed out. Camera brightness during the first
mode was comparable to pre-HPD brightness. No live desktop was verified.

The lab-only apple_tmu_init experiment defaults off. On an eligible
new bonded native first hop it holds the two ports inhibited while
posting time and configuring rates, then enables the upstream
router's responder before the downstream requester. It excludes
discovery of existing tunnels, resume, mode changes and the older
pulse experiment. It does not change display settings or replay an
event on a running link. Reversing two writes of zero in isolation
would still leave both gates open.

A local host test compiled the changed C functions against simulated
configuration operations. It checked 256 manager combinations, six
original helper paths, four initial gate combinations, four missing
capabilities and ten single-operation faults. Only the eligible
combination selected the new path. These tests model control flow,
not hardware. The next comparison must first verify actual initial
ordering and transmitted responses, then follow-ups, bounded misses
and optical output. If the responses remain absent, investigate host
controller initialization. If replies return while video still fails,
separate the clock result from the display failure.

## Initial synchronization results on build 31

The direct link bonded at 20 Gb/s per lane in both directions. The
kernel logged the new initialization path once. The configuration
observer had expired before attachment and recorded zero transactions.
The initial write order remains unverified. The measurements below
cover an already enumerated link before display setup.

After priming each side, 160 independent intervals per endpoint covered
about 2.01 s. No timing counter saturated in this sample.

| Endpoint | TSNOS received | TSNOS sent | Follow-ups received | Follow-ups sent |
| --- | ---: | ---: | ---: | ---: |
| Host DFP | 125,811 | 125,811 | 0 | 125,811 |
| Peer UFP | 125,793 | 125,793 | 125,793 | 0 |

All missed response, missed follow-up and bad time counters were zero.
A second sample of 160 intervals again showed about 62,500 exchanges/s
and zero misses. The windows on the two ends are offset. The counts
show a working exchange without establishing phase lock or pairing
individual events. A later long setup interval saturated the counters
and is excluded from the rates. The prior build showed zero replies
on freshly initialized links. The different sampling ages prevent
attributing the change to the patch from this run alone.

### Display setup stopped at a different link rate

Both adapters advertised HBR3 ×4. The software HPD request came
483.47 s after tunnel activation. About 43 ms later receiver discovery
completed and the manager accounted for 17,280 Mb/s. The guarded
event reader returned ENOLINK about 50 ms after the request and
sampling stopped. Controller callbacks subsequently requested rate
0x14 and four lanes, consistent with HBR2 ×4. These observations
describe a request and a budget. Successful training was never
established. The DP OUT adapter withdrew about 2.19 s after HPD.
The manager started another DP tunnel about 2.77 s later on the same
USB4 attachment. No mode was selected. Camera luminance stayed low
across 723 frames. No display retry was issued.

The previous build also had a delayed start at 286.56 s with the
same budget and DP teardown at 2.18 s. Its four subsequent direct
starts at 7.16 to 7.38 s reported 25,920 Mb/s. The comparison is
observational. Repeat at the original attach-relative time with the
observer present before enumeration. Compare gate writes, responder
counts before display preparation, common versus advertised limits,
controller requests, mode selection and optical output separately.
Do not infer a trained rate from the path ceiling or force a specific
rate on a sink that negotiates a lower limit.

## Matched direct start on build 31

This working optical control used the same 5120 × 2160 timing,
341.8 MHz pixel clock, RGB 10 bpc SDR and HBR3 ×4 path as the last
build 30 comparison. Both were fresh direct, bonded USB4 attachments.
The lab setup requested HPD 7.097 s after tunnel activation on build 31
and 7.162 s on build 30. Extending the observer's wait for the cable
kept the delay after attachment essentially unchanged.

The trace retained 4,152 of 4,152 events. Both port DTS fields initially
read zero. The manager submitted writes to inhibit first the host and
then the peer. The peer interval was set to 16 µs. Each port read back
as inhibited before its enable write. The host enable submission preceded
the peer's by 151 µs. Subsequent reads found both enabled. These are
configuration transactions, with no measurement of the precise times at
which the hardware applied the writes.

| Observation | Build 30 | Build 31 |
| --- | ---: | ---: |
| Pre-arm host requests received / replies sent / follow-ups sent | 512 / 0 / 0 | 605 / 605 / 605 |
| Pre-arm peer requests sent / replies received / misses | 510 / 0 / 511 | 602 / 602 / 0 |
| First controller rate requests | 0x1e twice | 0x1e once |
| First controller lane requests | 0, 4, 0, 4 | 0, 4 |
| First mode outcome | Interface terminated | Active through capture |

The short windows differ in duration. Endpoints and individual fields
have separate sampling instants. After the first mode report, complete
windows on build 31 included 945,571 requests received by the host, 945,571 replies
and 945,570 follow-ups. The peer recorded 945,590 requests, replies
and follow-ups each. No missed response, missed follow-up or bad time
was reported. A saturated long wait earlier in preparation is excluded.
The display controller reported one HPD assertion and one mode selection.
The camera distinguished the two successive color bar arrangements on
the external screen. This verifies that the output could change.

A subsequent passive two-minute observation on the normal desktop
gave 600 Main counter reads spanning 119.79 s and averaging 5,185,882
packets/s. All 600 guarded input samples returned zero. Each of the
599 intervals averaged above 5.04 million packets/s even using the
widest read bounds. After warm-up the camera yielded 3,611 usable
frames with regional mean luminance from 80.33 to 82.52 on a 0–255
scale. Three frames could not be decoded. The longest gap between
usable samples was about 100 ms. Neither interval averages nor these
brightness statistics exclude brief dropouts or single-line artifacts.

In 24 subsequent host–peer–host triplets, the peer's computation
timestamp advanced at every step. Time and frequency offsets were
nonzero in all 24 samples. The frequency offset ranged from −2.864
to −2.800 ppm. On the earlier failed build 30 run all three fields
stayed zero in 85 triplets. These measurements show an active
correction process. They cannot certify clock accuracy.

The cached connector still reported BAD and had no EDID blob during
working video. In the Apple driver, `dcp_hotplug()` sets BAD when a
connected display has no valid mode yet. The log shows exactly this
state before the first selection. Check the flag's lifetime separately
from transport health. Using it alone to restart the link risks
interrupting a working display.

This single matched start supports the initialization hypothesis. It
does not isolate which part of the sequence mattered or establish
reliability on other sinks. Repeat the same start with the experiment
disabled and then enabled on the same kernel. Keep topology, setup
timing and display policy fixed. Track the timing exchange and optical
output independently in both runs.

## Same-boot control with the original sequence

On the same build 31 boot, a new physical attachment with the
experiment disabled reproduced the earlier failure. The direct
bonded path, HBR3 ×4 budget, display policy, 341.8 MHz pixel clock,
5120 × 2160 timing and 10 bpc RGB SDR selection matched the working
run. The software HPD request came 7.313 s after tunnel activation,
compared with 7.097 s previously.

All 3,876 trace events were retained. The manager set the peer
interval to 16 µs, then read and wrote zero to the peer DTS field,
followed by the same operation at the host. The trace shows no
initial inhibition on either port.

| Measurement on build 31 | Responder first | Original sequence |
| --- | ---: | ---: |
| Host requests received before input preparation | 605 | 604 |
| Host replies and follow-ups in that window | 605 each | 0 each |
| Peer missed responses in its own short window | 0 | 598 |
| Peer correction timestamps populated in later triplets | 24/24 | 0/24 |
| First mode Main packets/s | 5,185,852 over 15.13 s | 5,183,350 over 0.84 s |
| First mode outcome | Visible changing picture | Interface terminated |

Over 24.44 s with the original sequence the host received at least
1,378,593 timing requests and counted zero replies and zero follow-ups
sent. The peer's time and frequency offsets also stayed zero across
all 24 later samples. The first divergence in the timing exchange
was observable before the display input was prepared.

The old sequence produced two requests for rate 0x1e and two lane
cycles from zero to four. The controller terminated the interface
1.086 s after reporting the mode. The camera brightness during the
first mode stayed near the pre-HPD level. HPD asserted again 2.256 s
after termination. No second mode completed. Starting half a second
after that assertion, 71 reads spanning 14.65 s averaged 99,353
Main packets/s, consistent with idle traffic. A page flip timed out
even though the connector again showed connected and enabled.

The guarded input value first read 2 near the first controller HPD
assertion and stayed 2 through the last sample. The prior read was
about 49 ms earlier. All 116 startup samples in the working run
were zero. A FIFO error was logged about 1 ms after the software HPD
request on this control. FIFO errors also occurred after physical
removal of the preceding working link, before software teardown.
The input value and FIFO reports alone do not identify a cause.

Reverting the initialization sequence on the same kernel brought
back both the missing timing responses and the display failure.
Repeat with the experiment enabled to test reversibility. Attachment
history and timing remain possible confounders. This test does not
distinguish the effect of inhibiting both ports from the order in
which they resume.

## Same-boot confirmation with the new sequence restored

The third fresh attachment restored the timing exchange and visible
video. All three starts used the same boot, direct dual-lane USB4 path,
HBR3 ×4 budget, controller timing and 10 bpc RGB SDR selection at
5120 × 2160 and 30 Hz. The experiment changes initial synchronization
on the first link. The display settings remained fixed.

| Observation | New | Original | New again |
| --- | ---: | ---: | ---: |
| Seconds from tunnel activation to software HPD | 7.097 | 7.313 | 7.174 |
| Host requests received before DP preparation | 605 | 604 | 600 |
| Replies sent in that window | 605 | 0 | 600 |
| Follow-ups sent in that window | 605 | 0 | 600 |
| Peer correction timestamps populated | 24/24 | 0/24 | 24/24 |
| First mode rate requests | 1 | 2 | 1 |
| Guarded input samples with value 2 | 0/116 | 98/133 | 0/116 |
| First mode result | Visible | Terminated | Visible |

The last trace retained all 3,748 events. Both ports initially read
DTS clear. Both read back inhibited after the manager set DTS. The
manager submitted the host enable 152 µs before the peer enable.
This measured gap is incidental. Avoid adding a fixed delay to the
driver. The first timing difference precedes display setup. The
later input event is an observation, with no attempt to replay it.

On the final start the controller selected a mode once. The camera
distinguished both color bar arrangements in sequence. During the
following desktop observation, 600 counter reads over 119.79 s gave
5,185,857 Main packets/s. All 600 input samples were zero. All 3,617
post-warm-up camera frames decoded, with a maximum gap of 36.1 ms.
The peer computation timestamp advanced in every one of the 23
successive comparisons. No missed response, missed follow-up or bad
time was reported during the initial capture. The cached connector
still showed BAD even with visible output.

This reversal supports a causal role for the initialization sequence
on this path. It does not isolate initial inhibition from enable order,
explain every display failure or establish that other routers, wake,
higher refresh rates or HDR behave the same way. The measurements
cannot exclude short visual defects.

### Separate offline check of the HiFi-Bi parameters

The USB4 Connection Manager Guide, Table 7-3 and §7.4.3.4.1, specifies
a downstream measurement window of 800 and four averaging constants
of 8 for HiFi-Bi. All 72 peer snapshots across these starts had those
values, including the failed control. The settings do not explain
the difference between the runs.

The experimental start helper assumes those values are already
present. In a host-side simulation using the compiled C helpers,
failure at the first port enable led the cleanup path to apply Off
parameters. A subsequent start with retained register contents
returned success with a zero window and zero averages. A simulated
LowRes initial state also kept its previous settings. An offline
variant that applied the requested mode parameters before enabling
the ports restored the expected values in both cases and propagated
injected parameter access failures. Treat this as a recovery case
for driver review. The hardware tests neither induced this failure
nor exercised the variant.

## 72 Hz HDR10 on the restored first hop

The direct connection stayed in place for the transition from the
30 Hz SDR control. The lab driver had no native EDID blob. The test
used a temporary, serial-free DRM override built from the controller's
reported display capabilities. The controller supplied the actual
timing list. Raising the temporary refresh filter and notifying the
desktop let GNOME select the existing HDR layout automatically. No
saved profile change or new display tunnel was needed.

| Layer | Observed result |
| --- | --- |
| Desktop | 5120 × 2160 at 71.998 Hz, BT.2100 |
| DRM | XR30 scanout, BT.2020 RGB, Type 1 metadata with ST 2084 |
| Display controller | 849.250 MHz, totals 5280 × 2234, full-range RGB 10 bpc, PQ, DSC off |
| USB4 | Two 20 Gb/s lanes per direction, HBR3 ×4 common capability |
| Camera | Both color bar arrangements detected in the requested order |

The pixel clock times 30 bits per pixel gives a nominal 25,477.5 Mb/s
including blanking, 442.5 Mb/s below the HBR3 ×4 payload ceiling.
This calculation differs from the active pixel payload and from
measured USB4 packet counts. It does not determine FEC or SSC state.
The controller's whole-Hz log prints 71. Dividing the pixel clock by
both totals gives 71.998 Hz when rounded to three decimal places.

During a two-minute desktop observation, 600 Main counter reads
spanning 119.79 s averaged 12,136,196 packets/s. The recorded low
word increased without wrapping. Even with the widest read bounds,
all 599 interval averages exceeded 11.89 million packets/s. The
active pixel payload alone would require at least 11.66 million
packets/s at 256 bytes per packet. All 600 guarded input samples
returned zero.

All 24 subsequent peer snapshots contained nonzero time and frequency
corrections. The computation timestamp advanced on every comparison.
There was no further mode selection, interface teardown, FIFO error
or flip timeout in the capture. The cached DRM link status still
reported BAD, just as in the working SDR mode.

The camera produced 3,613 usable frames after warm-up. Four could
not be decoded. Regional mean luminance stayed between 87.71 and
88.86 on a 0–255 scale, with a maximum usable sample gap of about
100 ms. The measurements cannot exclude short losses or line defects.

The desktop requested PQ with zero mastering luminance, MaxCLL
and MaxFALL fields. The camera verified changing pixels. A temporary
capability override on a single direct path remains a lab method.

### Sink confirmation after cycling the external output

On the same USB4 attachment, the desktop disabled only the external
output for about four seconds and restored the 72 Hz BT.2100 layout.
The internal panel stayed on. The controller selected the same
849.250 MHz timing and 10 bpc RGB PQ mode with DSC off. The camera
recorded the dark interval and the picture returning. The operator
confirmed that the display itself reported HDR on. This establishes
sink recognition. The transport of specific nonzero mastering values
remains unverified.
