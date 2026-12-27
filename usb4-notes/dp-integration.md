# For Humans — USB4 timing and external display integration

For the current hardware limits, test results and work remaining before
enabling the driver by default, see the [release criteria](dp-readiness.md).

Two independent review branches carry the reusable changes.

* **usb4/tmu-start** is based on Gravity WIP_270-thunderbolt at
  bfaa5a2ac960. Its touched files also match the four-branch integration
  baseline before applying the changes. The series handles time disruption
  errors and initializes a new bonded USB4 link entering HiFi-Bi from Off.
  No platform match, display identity, delay or live timing pulse is needed
  in this series. It leaves the CM choice of mode and the root interval
  policy alone.
* **usb4/dcp-modes** is based on Gravity bits/200-dcp at d6ebd54fbec7.
  It prefers exact pixel clocks, preserves external sync polarities,
  skips interlaced external entries that cannot yet be represented and
  filters unsafe physical color IDs before ranking. It keeps the virtual
  bootstrap choice separate.

The **usb4/dp-integration-lab** branch combines these changes with the
existing platform bring-up. It retains platform-specific route ownership,
PHY bypass and host timing policy. These dependencies still need separate
review. Neither review branch by itself brings up the entire display.

## What changed since the successful live test

The earlier same-boot comparison and monitor HDR confirmation are documented
in [the DP and USB4 review](dp-usb4-review.md). They used the experimental
sequence, manual routing and a temporary EDID override. Hardware validation
of the integrated changes on a direct link is described below.

The lab now reprograms the downstream HiFi parameters on initial setup,
including after error recovery has cleared them. It removes the timing
experiment switch and the old post-enable pulse path. The uncompressed
test transport excludes DSC-required colors before ranking and needs a
real SDR choice. The opt-in HDR check uses advertised PQ, BT.2020 RGB,
Type 1 and a matching full-range RGB10 PQ preset on that timing. Firmware
preset selection does not establish transmission of arbitrary mastering
metadata.

A prior external display trace on the 26.6 layout identifies the AV
service at endpoint 0x2a and the transmitter at 0x2c. An EDID request
targeted group 1, command 7 on the AV service. Only fragments of the
return were available for this comparison. Linux previously started
the AV service at 0x28 and sent incoming 0x2a messages to the transmitter.
No AV service binding or EDID read was evident on the running test path.

The new candidate checks the external firmware layout and RTKit endpoint
availability. It dispatches incoming messages to the endpoint owner and
tracks compact service replacement so an old read cannot populate the
new service's cache. The existing compact request size limit remains.
Service startup and EDID contents were checked on the first attachment.
Reconnect behavior still needs verification.

## Offline validation

| Area | Evidence |
| --- | --- |
| TMU | The manager and TMU C code ran against in-memory configuration spaces. Of 2,880 combinations, 54 eligible new starts changed and 2,826 preserved their access sequence. Single and paired failures were injected at 31 USB4 v1 and 33 v2 operations. Single-failure retries, timeout, missing capabilities and stale settings were exercised. |
| Timing | Two captured tables preserved all 12 physical selections. Reversed pairs differing by exact clock or sync polarity resolved correctly. Interlaced variants were dropped. The rounded-clock fallback rejected multiple possible clocks. Polarity interpretation still needs wider hardware coverage. |
| Color | The lab parser passed 30 directed cases, 1,024 exclusion combinations and 343 sink capability combinations. The connector check passed 4,096 synthetic states including inactive paths. |
| EDID | 16 endpoint combinations and 2,448 mock response cases covered malformed sizes, stale replies, error handling and legacy versus compact limits. DRM validity and transport were mocked. An independent block checker rejected 2,048 single-bit corruptions and 48 malformed CTA boundaries. |

## Next hardware checks

1. Start detached with the test display manager inactive. Verify the new
   build and the unchanged rollback set. Arm passive configuration tracing.
2. On attachment, require a complete trace. Verify both gates close before
   posting, the downstream interval is 16 microseconds and the parent gate
   opens first. Check replies and correction progress separately.
3. Start with the same low-refresh control. Require an AV announcement
   on the new endpoint, empty firmware and debug overrides, a stable
   native EDID, correct size and checksums, and matching CTA and controller
   color capabilities. Do not synthesize missing blocks.
4. Only then lift the test cap. Check actual timing, color, compression,
   page flips, traffic, camera and monitor HDR indication. A changed
   native identity may need a new desktop profile.
5. Repeat attachment, swap sinks and test a dock before proposing the
   combined result. Verify loss of HDR on an SDR-only sink and absence
   of stale EDID. The earlier Dell line artifacts and blackouts remain
   unverified on the new code.

## Detach after the HDR control

On the experimental kernel, the host logged control channel shutdown
485 ms after logging router removal. The filtered kernel log contained
no controller, PCIe or IOMMU faults for the session. The router and
tunneled PCIe devices disappeared and all nine monitored power domains
reached suspended state.

After confirming physical removal, the test harness cleared its matching
EDID override and released the display route. The connector then reported
disconnected and disabled. The timing experiment and PHY bypass were off
and the desktop profiles were unchanged. This was a coordinated teardown.
That control did not test automatic hot removal or native EDID.

## First detached boot of the native EDID candidate

The running kernel notes matched the private build containing the
endpoint and EDID cache changes. Installed files and rollback checks
passed. The external controller announced both transmitter ports on
0x2c. The external output was disconnected and disabled, the display
route was free, and the PHY bypass was off. Both firmware and connector
EDID overrides were empty. No external router was enumerated.

The display profiles matched the pre-reboot copies. The initial cap was
30 Hz. All six offline harness checks passed. The camera preflight
decoded 62 frames in two seconds and restored its prior settings.
The following attachment tested AV service discovery and EDID contents.

## Native EDID on the first direct USB4 attachment

The external DCP announced the compact AV service on endpoint 0x2a.
The connector supplied three EDID blocks with valid checksums, including
CTA flags for PQ, static metadata Type 1 and BT.2020 RGB. Firmware and
debug overrides were empty. The cached EDID was byte-identical across
the mode list refresh. This tests one monitor on one firmware layout.

The trace retained all 4,034 events. The host and peer disabled sync in
that order. The peer interval was set to 16 before sync reopened on the
host and then the peer. Readback showed intervals of 0 and 16, with sync
enabled and disruption clear at both ends. The first short sample saw
655 host requests and 655 replies. Four later peer timestamp samples advanced
and all four samples had nonzero offset and frequency corrections.

The test harness had to create its missing runtime lock directory after
enumeration. It rechecked the same idle tunnel before the only display
activation. The delay rules out using this run to estimate time from
insertion to picture. Relative to the software HPD request, DCP reported
the first completed mode at 1.94 s. The 30 Hz control used 5120x2160
RGB10 SDR over HBR3 x4 without DSC. Main traffic averaged 5.186 million
packets/s over the initial steady interval. Two camera frames failed
decoding during startup. A separate optical test saw both patterns in
order at 30 Hz.

### Raising the refresh cap on the same connection

After raising the cap from 30 to 72 Hz the desktop stayed at 30 Hz.
One temporary desktop configuration selected 5120x2160 at 71.998 Hz
in BT.2100. The controller selected full-range RGB10 PQ without DSC.
At a pixel clock of 849.25 MHz the nominal stream rate including
blanking is 25.4775 Gb/s. The external scanout used XR30. KMS held a
Type 1 PQ blob with zero luminance and content light level fields.
This does not establish what metadata reached the sink on the wire.

Across 600 reads spanning 119.79 s, the Main counter averaged 12.136
million packets/s. All 600 sampled input event values were zero. The
camera returned 3,614 usable frames after warm-up, including 3,596
within the traffic window. The longest gap was 36.1 ms. These checks
cannot exclude sub-frame artifacts or transients between samples.

The camera also saw both test patterns in order at 72 Hz. All 24
follow-up timing samples had nonzero corrections and advancing peer
timestamps. The log showed one HPD assertion and two completed modes.
There was no interface termination, display timeout, PCIe AER error
or monitored IOMMU fault during the test.

### Monitor confirmation with native EDID

The monitor displayed its HDR indicator after a temporary desktop
configuration disabled and re-enabled only the external output. The
requests were 4.25 seconds apart. The camera recorded a dark interval
and the picture returning. DCP selected the same 5120x2160 timing at
71.998 Hz and the same full-range RGB10 PQ preset without DSC. The
three native EDID blocks still passed validation with no override.

The USB4 tunnel stayed up throughout. This confirms that the monitor
entered HDR mode on this connection. It leaves physical reconnection
and the contents of individual HDR metadata packets untested.

### Why the cached link status needs separate review

DRM reported BAD at both refresh rates. The first hotplug worker ran
with a connected connector, 12 modes and no valid mode, about 39 ms
before the first mode selection. In this driver, the hotplug callback
clears valid_mode on a connection change. The worker sets BAD whenever
a connector with state is connected and lacks a valid mode. This path
can flag a new connection before any attempt to drive it. No power-on
failure was logged. No test forced the property back to GOOD.

A follow-up should distinguish first detection from the loss of an
active mode. Test both paths and retain the recovery notification for
a genuine failure. Also check EDID removal on disconnect, reacquisition
on reconnect and capability changes with a different sink. This direct
test does not validate a dock, automatic routing or other displays.

## Physical removal with the software display route still asserted

The USB4 log recorded the start of DP tunnel deactivation 0.777 ms
after router removal and control channel shutdown 483 ms after removal.
The external router and the associated PCIe root disappeared. All nine
monitored power domains reached suspended state.

At a sample 38.69 s after removal DRM still reported connected and
enabled. Its cached EDID still contained three valid blocks advertising
PQ, Type 1 and BT.2020 RGB. There was no logged DCP hotplug disconnect
at that point. The test harness was still holding software HPD high
with automatic routing disabled.

### Withdrawing software HPD on the same attachment

The final sample before release still showed 384 cached bytes 187 s
after physical removal. The harness then withdrew software HPD once.
DCP logged HPD removal, AV service teardown and a disconnect callback,
in that order. About 73 ms after the HPD removal log, a 10 ms polling
loop first observed a disconnected connector and zero cached EDID bytes.
It still reported enabled. The first disabled sample followed about
3.2 s later. These intervals describe observations on one desktop.

No forced connector detection or EDID override was used. The route
was released, the temporary PHY bypass was disabled and the original
refresh cap and service state were restored. The display profiles
were unchanged.

This separates transport removal from display notification. Once DCP
received the disconnect, DRM cleared its EDID. Automatic tunnel removal
still needs to notify the display path. The following test checks for
a fresh AV service read on reconnect.

## Reattaching the same sink on the same boot

The connector began disconnected and disabled with an empty EDID.
Both overrides were empty. The trace captured all 3,856 USB4 events
in the selected filter. The host and peer disabled and reopened sync
in the expected order. The first short interval counted 589 requests
and 589 replies on the host. Both ends reported sync enabled.

A filtered function trace distinguished a fresh read from presenting
the same identity again. Times are relative to the software HPD request.

| Observation | Elapsed time |
| --- | ---: |
| DPTX FIFO error with both clocks reported as zero | 2.9 ms |
| Compact AV service announcement on 0x2a | 22.9 ms |
| DCP reported HPD asserted | 1606.1 ms |
| AV service call from dcpavserv_copy_edid | 1720.5 ms |
| First DRM EDID update after the call | 1721.2 ms |
| First mode selection | 1766.4 ms |
| First completed mode | 1981.6 ms |

The interval from service call entry to connector update was about
0.65 ms. That interval includes host work.
All three blocks passed checksum and capability checks. The desktop
selected RGB10 PQ on the initial 5120x2160 mode at the 30 Hz test cap.
The first attachment had started in SDR.

The EDID remained byte-identical across the mode list refresh. Raising
the cap exposed 71.998 Hz but the desktop stayed at 30 Hz. The saved
72 Hz system profile did not fully match the native identity. A single
temporary layout selected 71.998 Hz. Both rates used HBR3 x4, full-range
RGB10 PQ and no DSC. The camera saw both patterns in order at each rate.
DRM continued to report BAD. The permanent profiles were unchanged.

At 71.998 Hz, the Main counter averaged 12.136 million packets/s over
119.79 s. All 600 sampled input event values were zero. The camera
returned 3,617 valid frames after warm-up with no sequence gaps. The sampled
plane and framebuffer IDs stayed constant during that interval. The separate
pattern test verified that the picture changed. No further FIFO error, HPD
assertion, display timeout or interface loss appeared in the log. All
24 follow-up peer timestamp samples showed nonzero corrections and
the timestamps advanced between samples.

### Interpreting the startup FIFO message

Two same-boot pairs of lab runs provide a comparison. Each pair ended
one session and started another with the same display. The two pairs
used different kernel configurations.

| Last recorded pixel clock before removal | M_VID_MON at next startup |
| ---: | ---: |
| 341.80 MHz | 0x3604 |
| 849.25 MHz | 0x8632 |

The ratios are close, 2.4846 for the clocks and 2.4844 for the reported
values. The latter message preceded selection of the new 341.80 MHz
mode. Retained state from the previous stream is one hypothesis. The
samples do not establish the cause of the interrupt or explain visible
artifacts on a different sink.

## Starting directly in the high refresh HDR mode

After the previous removal, DRM again cleared the EDID after software
HPD was withdrawn. The next attachment started from an empty cache and
the same saved profiles. This time the harness raised the temporary
refresh limit before asserting HPD, after checking that the common
capability was HBR3 x4. A capability check alone cannot guarantee the
negotiated rate. Readback after startup confirmed HBR3 x4.

The desktop selected 5120x2160 at 71.998 Hz in BT.2100 on its own.
DCP reported a single mode selection and completion, full-range RGB10
PQ at 849.25 MHz without DSC. There was no intermediate 30 Hz mode,
layout submission or forced rescan. The monitor showed its HDR badge.
The AV service read preceded mode selection and the native three-block
EDID passed validation with both overrides empty.

| Milestone after the software HPD request | Elapsed time |
| --- | ---: |
| DCP reported HPD asserted | 1601 ms |
| AV service call to read the EDID | 1715 ms |
| First mode selection | 1753 ms |
| Completed mode | 1965 ms |
| Sustained increase in camera brightness | 5007 ms |

The brightness marker used six consecutive samples over the midpoint
between the pre-request and settled levels. Four early frames failed
to decode after warm-up. A separate optical check saw both test
patterns in order. This run demonstrates a single modeset on one
reconnection in an existing desktop session. It does not measure time
from cable insertion or establish cold boot behavior.

The timing trace retained all 3,888 filtered events. The harness read
the event count before the writer had finished listing the operations
and stopped before attempting activation. After the writer exited, the
complete log passed the order check. The same idle tunnel passed the
live checks and was activated once. A revised launcher waits for the
writer to exit successfully before validating its output.

The zero-clock FIFO error recurred 2.3 ms after the software request.
The reported M_VID_MON was 0x8634 after a prior 849.25 MHz mode. This
time the new stream also used 849.25 MHz. The message occurred before
the new AV service announcement. DRM still reported BAD.

In the follow-up interval, 600 reads spanning 119.79 s showed 12.136
million Main packets/s on average. All 600 sampled input event values
were zero. All 24 peer timestamps advanced across the follow-up series
and had nonzero corrections. After warm-up, the camera returned 3,614
valid frames. Four frames failed decoding in two pairs, leaving gaps
up to 100 ms between usable observations. The camera cannot exclude
brief interruptions.

### Why a refresh limit is insufficient

Two cached RGB10 PQ timings on this connection illustrate the difference
between a test limit and a bandwidth check. These are nominal pixel
clock times bits per pixel, including blanking.

| Timing | Nominal stream rate | Within nominal HBR2 x4 payload |
| --- | ---: | --- |
| 3440x1440 at 72.000 Hz | 11.664 Gb/s | Yes |
| 5120x2160 at 71.998 Hz | 25.478 Gb/s | No |

The two timings round to the same refresh rate. A general driver needs
to consider the chosen color format, the actual link and the available
tunnel bandwidth. The table is arithmetic on the cached modes. No
HBR2 link was exercised in this run.

## For Humans — uncompressed SST link limits, offline validation

The experimental tunnel now uses the rate and lane count accepted by
the transmitter callbacks. A maximum lane count query can return four
while the active configuration uses two. The driver records those
values separately. Until both settings are available, it rejects the
tunneled mode. The external refresh limit remains a diagnostic control
for other paths.

For 8b/10b SST, compare the firmware pixel clock times the selected
bits per pixel against the DP payload. The DRM helpers include line
symbol rounding and 6000 ppm for SSC and reference clock variation.
The static USB4 connection manager can reduce the capabilities copied
to the adapter. This check relies on the transmitter honoring those
limits. It cannot verify an independent USB4 allocation, resize one or
coordinate competing streams. The lab PHY bypass also means a callback
alone cannot prove physical link training.

### Results with a cached timing table

| Timing | Clock | HBR2 ×4 SDR | HBR2 ×4 PQ | HBR3 ×4 PQ |
| --- | ---: | --- | --- | --- |
| 3440×1440 at 72 Hz | 388.80 MHz | RGB10 | RGB10 | RGB10 |
| 5120×2160 at 50 Hz | 574.86 MHz | RGB8 | Rejected | RGB10 |
| 5120×2160 at 72 Hz | 849.25 MHz | YCbCr 4:2:2, 8 bpc | Rejected | RGB10 |

At 574.86 MHz, 30 bpp uses 17.246 Gb/s before margin and 17.349 Gb/s
with margin. The HBR2 ×4 payload is 17.280 Gb/s. The 849.25 MHz PQ
mode requires 25.630 Gb/s with margin, within HBR3 ×4 at 25.920 Gb/s.
The fallback depends on the safe, uncompressed SDR colors offered for
each timing. A PQ request never falls back to SDR. The connector still
excludes 4:2:0.

An offline C harness compiled the parser, transmitter callbacks, DRM
bandwidth functions and connector checks with mocked I/O and locking.
Address and undefined behavior sanitizers covered the following cases.

- 12 cached timings, four link rates, three lane counts and two color
  requests gave 288 decisions.
- 1,008 combinations of width, rate, lane count, encoding and depth
  accepted the maximum integer kHz clock and rejected one kHz above
  it. The expected limit came from rounding each scanline to an
  integral number of symbols per lane.
- A separate parser replay checked 30 directed cases and 1,024
  combinations of unsafe and compression exclusions. A further 4,096
  connector states checked existing non-tunnel HDR behavior.
- Mocked callbacks covered a zero lane count, invalid settings,
  short messages, PHY failures, a maximum query and teardown.

### Next hardware checks

Keep the diagnostic limit at 30 Hz. On a fresh attachment compare
the accepted transmitter settings against the negotiated DP adapter
values, then verify the first firmware selection, desktop HDR state,
traffic and camera. A separate constrained route is needed to test
fallback on hardware. The earlier direct start used the temporary
72 Hz limit. The new checks have only run offline.

### Physical removal after the direct start on the previous kernel

The earlier single 72 Hz HDR selection ran with the temporary refresh
limit. The switch unplug report followed the mode report by 1,339.43 s.
The log contained one FIFO message before mode selection and none from
selection to physical removal. The USB4 control channel stopped 481 ms
after the unplug report.

With the lab route still held, 66 FIFO messages appeared between 3.073
and 3.575 s after the unplug report. No display HPD removal appeared
during this observation. The front-left partner, USB4 devices and PCI
domain were gone and all nine power domains were suspended. DRM still
reported the connector as connected and enabled with 384 cached EDID
bytes. These observations precede the explicit software release.

This distinguishes teardown errors from errors during streaming. A
future automatic route owner should retire the display on tunnel loss
and check that the cached connector state clears without a forced
detect. The log alone cannot establish the cause of the FIFO messages.

After physical removal, the explicit software HPD deassertion produced
an AV service termination and HPD removal. The cached connector then
reported disconnected and disabled with zero EDID bytes. The route
was idle and all nine power domains remained suspended. This confirms
that explicit teardown cleared the stale display state in this run.
Automatic teardown on tunnel loss still needs implementation.

## For Humans — link budget kernel boot and test setup

The private lab kernel with the new DP link checks booted and matched
the built kernel notes. The previous kernel and its modules passed the
rollback checks. The DRM display helper and CEC core are now built in.

Before attachment, the route was idle, the external connector was
disabled, and there was no cached EDID or EDID override. The saved
desktop and greeter profiles matched the previous test. The diagnostic
refresh limit remained at 30 Hz. The observer enabled transmit and
receive tracing before the cable request. It waits for the capture
process to exit before validating the initial timing configuration.
Offline tests rejected a partial log, a late writer failure, diagnostic
output on stderr, an empty capture and reordered writes.

This establishes the boot and capture baseline. The first hardware
selection and negotiated link still need separate verification.

## For Humans — first attachment with the link budget check

**72 Hz passed. Automatic HDR on the first selection failed.** The
diagnostic limit stayed at 30 Hz throughout. A temporary color-only
request subsequently reached PQ at the original timing.

The initial capture retained all 3,922 entries and passed the timing
order check. After the software HPD request and before the DCP hotplug
report, DPTX accepted rate code 30 and four active lanes after an
initial zero. DP IN reported the completed HBR3 ×4 negotiation.
This agreement checks the direct static route only. USB4 ran at
two 20 Gb/s lanes each way.

The AV service read the native EDID before mode selection. All three
blocks passed checksum checks, and the EDID advertised BT.2020 RGB,
PQ and static metadata type 1. No override or forced rescan was used.

| Event | Time from software HPD request |
| --- | ---: |
| HPD assertion | 1,602 ms |
| EDID service call | 1,688 ms |
| First mode selection | 1,735 ms |
| First completed mode report | 1,948 ms |

The first mode was uncompressed 5120×2160 at 71.998 Hz, 849.25 MHz,
full-range RGB10 SDR. GNOME exposed HDR but selected SDR. The cached
connector had default colorspace and no HDR metadata. The saved system
HDR entry differed from the current monitor identity in the serial
field. The user entry also differed in vendor and product. This is a
candidate explanation for the first selection. A previous reconnect
in a session where HDR had already been requested used PQ immediately.

Mutter accepted a verify-only request followed by one temporary
change to the external color mode. The same timing completed in PQ
296 ms after the second selection. DCP reported full-range RGB10
without DSC and DRM exposed BT.2020 RGB with type 1 PQ metadata.
Both saved layouts remained byte-identical. The display responded to
two successive test patterns in the expected order.

The subsequent 120 s observation covered 600 traffic reads and 600
input-event samples. Main traffic averaged 12.136 million packets/s.
All sampled input values were zero. After warm-up the camera returned
3,617 usable frames with no sequence gaps and a maximum interval of
36.1 ms. Sampling cannot exclude shorter dropouts. There were no
logged FIFO, AER or DART faults during the test. All 24 subsequent
peer timing samples had advancing timestamps and nonzero corrections.

The cached DRM link status remained BAD in both modes. The hotplug
worker logged a connected display with no valid mode before the first
selection, a condition that sets BAD in the current driver. This
status needs separate investigation. The run does not establish
fallback on a constrained link or explain the other display's faults.

### Physical removal on the link budget kernel

The last PQ mode report preceded the switch unplug by 1,246 s. No
FIFO messages appeared during that interval. The USB4 control channel
stopped 480 ms after unplug. The first of 66 FIFO messages followed
at 482 ms and the last at 4.348 s. The previous kernel also logged
66 messages after removal, with different timing.

Before the explicit release the connector still reported enabled and
retained 384 cached EDID bytes. The software HPD removal at 18.259 s
cleared the connection. The subsequent check found the connector
disabled, zero cached EDID bytes, the route idle and all nine power
domains suspended. The elapsed time includes waiting for the manual
test procedure. It does not measure the cost of the release itself.

### Same-session reconnect with the link budget check

The LG came back in 5120×2160 at 71.998 Hz, full-range RGB10 PQ,
without a layout request on reconnect. The initial selection was the
only one and completed 1.978 s after software HPD. The refresh limit
remained at 30 Hz and the saved profiles were unchanged. This session
had previously received a temporary HDR request. The result does not
establish automatic HDR on the first attachment after login.

All 3,929 configuration trace entries were retained. The accepted
DPTX settings and negotiated adapter capability agreed on HBR3 ×4.
The native three-block EDID was read before the first mode selection.
The camera saw both test patterns in order. We ended the follow-up
early after 50 s with 251 traffic samples averaging 12.136 million
Main packets/s. All 251 input-event samples were zero. One zero-clock
FIFO message preceded selection. None occurred in the streaming check.

### Why DRM reported BAD on this reconnect

The filtered function trace recorded the following sequence. Times
are relative to the software HPD request.

| Time | Event |
| ---: | --- |
| 1,727.497 ms | DCP hotplug worker entered |
| 1,727.501 ms | Link status setter called from the hotplug worker |
| 1,728.999 ms | Native EDID service call |
| 1,766.669 ms | First mode selection |
| 1,977.987 ms | Completed PQ mode report |

The worker logged a connected connector with no valid mode. Its only
call to the link status setter passes BAD. The trace identified the
caller, and the source supplies the argument. The call preceded the
first selection by 39.168 ms. There was no power-on error. The cached
property remained BAD even while the camera verified the picture.
On this path, the lack of a mode before initial selection is enough
to trigger the report.

### Testing physical removal on a direct USB4 connection

Earlier unplug tests removed the Thunderbolt path while the test owner
still held the display route. Cached DRM state remained connected and
enabled with 384 bytes of EDID until the owner withdrew software HPD.
This is separate from the initial link status issue.

The software connection manager already emits a domain change with
`TUNNEL_EVENT=deactivated` and a `TUNNEL_DETAILS` string naming both
adapters. See `tb_tunnel_deactivate()` and `tb_tunnel_event()`. The
direct test can use this signal without adding a kernel interface.

The observer in `tools/dp_loss.py` waits for both the matching DP
event and domain removal. Subscribe before validating the held
attachment. Discard on suspend, replacement, overflow or timeout.
The test owner must independently confirm physical detach, no active
PCIe tree, suspended power domains and the same route under its lock.
Drain pending events and recheck before each write. Withdraw the
software HPD request first and wait for DRM to disable the connector
before releasing the crossbar. Check that cached EDID is empty.

This is a one-shot lab test with a coordinated unplug. Userspace
cannot atomically exclude a replug between a check and a write.
A persistent dock can lose a DP output while its domain stays live.
That case needs ownership tied to the lifetime of the individual
tunnel. Domain removal would be the wrong prerequisite there.

Run `python3 -I tools/test_dp_loss.py` offline to exercise matching,
loss in either order, replacement, timeout and queue errors.

### Direct removal result with a one-shot owner

Two removals on the same boot followed a working 5120×2160 72 Hz
RGB10 PQ session. Times start at the kernel switch-unplug message.
FIFO counts use the first 15 seconds after each unplug.

| Milestone | Manual release | Event-driven release |
| --- | ---: | ---: |
| Control channel stopped | 480 ms | 475 ms |
| DCP disconnect worker | 18.317 s | 596 ms |
| Software HPD withdrawal returned | 18.327 s | 605 ms |
| Display power-off path reached | 21.580 s | 4.295 s |
| Crossbar deselected | 21.632 s | 4.312 s |
| Logged FIFO error interrupts | 66 | 0 |

The manual interval included waiting for operator confirmation.
The event-driven owner saw both notifications and a cached 384-byte
EDID. It waited for connector disable before releasing the route.
The final connector was disconnected and disabled with an empty EDID.
All nine monitored domains suspended and the service state was restored.

This one comparison suggests prompt withdrawal can avoid the FIFO
burst. It does not establish a safe delay threshold. Most remaining
time was between software HPD completion and display power-off.
Separate compositor response from kernel commit time before trying
to shorten that interval. No kernel changes separated these runs.

### Distinguishing stale link status from a fresh connection

After the previous automatic release the external connector was
disabled with no assigned CRTC, no cached EDID and link status BAD.
A new boot with the CRTC assignment guard started with no assigned
CRTC, no cached EDID and status GOOD. Both observations used cached
DRM object properties. No connector reprobe was requested.

The two private builds use identical configurations and differ only
in the DCP hotplug worker. The candidate booted with the display
detached, the refresh parameter at 30 and no external mode selected.
A fresh boot alone can clear stale state. This baseline cannot
establish that the change fixes the first hotplug.

For the attached check, timestamp both ends of the cached property
read on the connector-specific DRM hotplug event. Require the read
to begin after the worker starts and finish before the first mode
selection with no CRTC assigned. A late read is inconclusive. Check
for GOOD again with a CRTC assigned after the mode is enabled.

### Direct attachment with the CRTC assignment guard

The external connector stayed GOOD through the first hotplug. A
connector-specific DRM uevent woke the cached property reader.
The read began 131 microseconds after the hotplug worker entered
and ended 49.585 ms before DCP selected a mode. The CRTC ID was
still zero. The enabled connector also reported GOOD, both after
initial selection and after a temporary desktop color change.
This covers a fresh attachment. Recovery from a genuinely bad
active link still needs separate validation.

The USB4 configuration trace retained all 3,832 entries. The
direct link used two 20 Gb/s lanes in each direction. DPTX accepted
HBR3 and four lanes between the HPD request and the DCP hotplug
report. The negotiated DP link matched. The native EDID service read
preceded selection and the three blocks passed their checksums. The
refresh parameter remained at 30 throughout.

| Selection | Timing | Color | Trigger |
| --- | --- | --- | --- |
| First | 5120×2160 at 71.998 Hz | RGB10 SDR | Desktop on attach |
| Second | Same | RGB10 PQ | Temporary color change |

The first mode report arrived 2.054 s after the software HPD
request. Both modes used a pixel clock of 849.25 MHz without DSC.
The PQ mode report followed selection by 269 ms. KMS exposed
Type 1 PQ metadata. The active monitor identity differed from the
saved system layout in the serial field. The saved layouts stayed
unchanged. Automatic HDR on this first attachment remains unproven.

The fixed-duration camera check saw just two samples of the first
pattern and failed its three-sample threshold. A separate check in
PQ waited for the camera to deliver frames and then for three
consecutive detections of each pattern in order. It passed without
retraining. No FIFO, AER or DART error was logged in the checked
interval.

### Where the disconnect interval went

On the same direct PQ session, removal completed with a disabled
connector, GOOD link status, no CRTC, an empty EDID and all nine
power domains suspended. Times use the switch unplug as zero.

| Event | Elapsed |
| --- | ---: |
| Connection manager starts DP deactivation | 0.81 ms |
| Control channel stops | 485.52 ms |
| One FIFO interrupt | 489.87 ms |
| DCP hotplug worker starts | 1,621.73 ms |
| First group of connector queries | 1,623.74 ms |
| Software HPD withdrawal returns | 1,631.16 ms |
| Second group of connector queries | 4,415.47 ms |
| Atomic request that disables the CRTC | 4,435.57 ms |
| Apple CRTC disable callback | 4,435.86 ms |
| Crossbar deselected | 4,536.90 ms |

The two groups of connector queries were 2.792 seconds apart.
The same task entered the atomic ioctl and the disable callback
283 microseconds apart. The hardware-done helper ran another
27 microseconds later. Other atomic updates continued between
the groups. These timings locate the long wait before submission
of the disabling commit.

Mutter 50.6 uses a three-second timer to confirm a disconnect
before updating the desktop. See [the connector state handling](
https://github.com/GNOME/mutter/blob/50.6/src/backends/native/meta-kms-connector.c#L1173-L1255).
That behavior fits the trace. The trace did not instrument the
compositor timer. Keep the crossbar release ordered after disable.

There was also a measurement cost. This run configured filtered
function tracing after domain removal and before withdrawing HPD.
Two detached checks measured 1,001 and 965 ms to prepare it.
That is enough to account for most of the extra delay compared
with the previous untraced release. Keep this setup out of the
normal unplug path. The FIFO interrupt preceded trace setup.

### Direct reconnect with a shorter pre-clock wait

This lab run replaced thirty 100 ms sleeps with two. The owner
checked the idle, untrained input before and after each interval.
The guarded kernel clock operation still checked the armed state
and clock lock. No timing pulse or retry was used.

Each reconnect followed a temporary PQ request in the same
desktop session. Both went straight to 5120×2160 at 71.998 Hz
in uncompressed RGB10 PQ. The cold attachment above started in
SDR. This comparison does not establish first-login HDR policy.

| Interval in seconds | Prior HDR reconnect | Short wait HDR reconnect |
| --- | ---: | ---: |
| DP activation starts to pre-arm sample | 3.561 | 3.509 |
| Pre-arm sample to first clocked sample | 3.439 | 0.293 |
| Clocked sample to software HPD request | 0.347 | 0.324 |
| Software HPD request to first mode report | 1.978 | 1.984 |
| Total | 9.325 | 6.110 |

The timestamps use the same markers within each boot. They exclude
cable insertion and USB4 discovery. The builds also differ in the
link-status fix. Of the 3.214 s total difference, 3.146 s was
between samples bracketing input preparation. On the shorter run,
arm completion to clock completion took 248 ms including checks.

All 3,958 trace entries were retained. The 52 short DPRX polling
timeouts preceded software HPD. Capability discovery completed
30.7 ms after the request. A single FIFO message at 2.6 ms showed
zero pixel and link clocks. No further FIFO messages appeared in
the checked interval. No mode change or link retry followed.

DPTX and the negotiated capability agreed on HBR3 ×4. Cached
link status was GOOD 51.6 ms before selection and remained GOOD
when enabled. The native three-block EDID passed validation. The
camera confirmed both patterns in order and the desktop exposed
Type 1 PQ metadata. The refresh parameter stayed at 30. This
validates the direct path on one setup, with no new kernel delay
or display-specific policy.

### Removing trace setup from the disconnect path

On the next physical removal the owner used monotonic timestamps
without setting up a function tracer after tunnel loss. Both
measurements below start at the switch unplug message and use
the same kernel and desktop session.

| Event | With trace setup | Without trace setup |
| --- | ---: | ---: |
| Control channel stopped | 486 ms | 477 ms |
| Software HPD withdrawal returned | 1,631 ms | 620 ms |
| Display power-off path reached | 4,436 ms | 3,840 ms |
| Crossbar deselected | 4,537 ms | 3,927 ms |
| FIFO messages in the next 15 s | 1 | 0 |

The 1.011 s reduction through HPD withdrawal agrees with the
detached trace setup measurements. The interval from that return
to display power-off still varied between runs. Keep these two
intervals separate when measuring a change to the driver.

The connector ended disabled with GOOD link status, no assigned
CRTC and no cached EDID. The nine monitored domains suspended
and the test owner restored its temporary settings.

### A single inspection before direct reconnect

Two reconnects on the same kernel and desktop used the short
pre-clock wait. The second recorded device identity when the
router appeared and checked it again after capture, under the
route lock and immediately before configuration. One complete
inspection replaced three overlapping passes. The changes were
confined to the test harness.

| Interval in seconds | Three inspections | One inspection |
| --- | ---: | ---: |
| Start of DP activation to pre-arm sample | 3.509 | 2.052 |
| Pre-arm sample to first clocked sample | 0.293 | 0.301 |
| Clocked sample to software HPD request | 0.324 | 0.343 |
| Software HPD request to first mode report | 1.984 | 1.972 |
| Total | 6.110 | 4.668 |

The remaining full inspection took 715 ms. The measurement starts
after USB4 discovery. The 24% reduction reflects less work in the
test harness. It cannot predict a production driver speedup.

All 4,082 configuration trace entries were retained. DPTX and
the negotiated adapter configuration agreed on HBR3 ×4. The
35 short receiver polling timeouts all preceded software HPD.
The receiver read completed 42 ms after that request. As in
the prior reconnect, a single FIFO message with zero clocks
preceded selection. There was no retry or streaming FIFO error
in the observation window.

The connector was GOOD 45.6 ms before selection and when enabled.
The native EDID passed validation. The only mode was 5120×2160 at
71.998 Hz, uncompressed RGB10 PQ with Type 1 metadata. Both camera
patterns passed in order. The desktop retained its earlier temporary
color setting and the harness made no new layout request.

The lab still supplied 0x82 to the maximum-rate query. The
accepted link setting was 0x1e. These are different callbacks.
The successful mode alone does not establish what 0x82 means or
whether it is required.

### Maximum-rate reply on a direct HBR3 tunnel

After the single-inspection run, physical removal returned from
software HPD withdrawal at 611 ms and released the crossbar at
3.616 s. There were no FIFO messages after that unplug.

The next attachment changed only the forced maximum-rate answer.
The two runs used the same boot, desktop session, cable path,
untrained HBR3 ×4 capability checks and short pre-clock wait.
Command 7 calls and replies were matched by interface and tag.
Commands 9 and 12 independently confirmed the active rate and lanes.

| Observation | Previous | Comparison |
| --- | ---: | ---: |
| Command 7 maximum-rate reply | 0x82 four times | 0x1e four times |
| Command 9 accepted rate | 0x1e | 0x1e |
| Command 12 final lane count | 4 | 4 |
| DP activation to first mode report | 4.668 s | 4.752 s |
| Main packets per second over six samples | 12.136 million | 12.136 million |

Both selected uncompressed 5120×2160 RGB10 PQ at 71.998 Hz on
the first and only mode selection. The negotiated adapter settings
matched HBR3 ×4. The new run retained 4,218 of 4,218 configuration
trace entries. Link status was GOOD before selection and when
enabled. The native EDID, Type 1 metadata and both camera patterns
passed. One zero-clock FIFO indication preceded video in each run.

The display worked without 0x82 on this path. The result does
not explain that value or establish behavior on other tunnels.
Both runs still used an explicit override. Neither compact trace
contained a command 18 HPD-support query during the capture window.
The next control is to leave both capability parameters at their
driver defaults and check the returned values.

### Direct HBR3 with driver capability defaults

On removal of the forced HBR3 control, software HPD withdrawal
returned at 608 ms and the crossbar released at 3.813 s. The
cached EDID cleared. No FIFO errors followed the unplug.

For the next connection the harness left both maximum link rate
and HPD support at driver defaults throughout. The route still
used the lab PHY bypass and a single software HPD assertion.
All four maximum-rate replies were 0x1e. The transmitter accepted
0x1e and four lanes after the HPD request and before the DCP
hotplug report, matching the HBR3 ×4 tunnel.
None of the three captures saw an HPD-support query, so the
default reply to that query remains untested.

The first mode report came 4.595 s after DP activation. The 34
short receiver polling timeouts preceded HPD. The receiver read
completed 20 ms after HPD. One FIFO message at zero clocks preceded
selection. All 3,892 configuration trace entries were retained.

The only selection was uncompressed 5120×2160 RGB10 PQ at 71.998 Hz.
Link status was GOOD before selection and when enabled. The native
three-block EDID, Type 1 metadata and both camera patterns passed
in the existing desktop session. The bonded link ran at 20 Gb/s per
lane in each direction with no AER or DART errors observed.

This establishes that the two overrides can be omitted on this
direct route. A lower negotiated tunnel limit still needs independent
coverage. The local PHY ceiling alone cannot describe that limit.

### Using the start of DP activation as a lab trigger

The previous connection released cleanly on unplug. HPD withdrawal
returned at 620 ms and the crossbar released at 4.026 s. The cached
EDID cleared with no FIFO messages after unplug.

The next connection used the same running kernel and driver defaults.
The rate rejection change above this kernel in the branch was tested
offline only. The harness replaced its 1.1 s wait after peer discovery
with a fresh kernel log record for the start of DP activation on the
expected route. It still checked the topology, timing configuration
and both adapters before preparing the transmitter. The activated
uevent comes after the receiver read on this path. Waiting for that
event before asserting HPD would introduce a circular dependency.

| Interval | Fixed wait | Activation trigger |
| --- | ---: | ---: |
| Peer discovery to end of trigger wait | 1.100 s target | 0.834 s |
| DP activation to pre-arm sample | 2.026 s | 1.738 s |
| HPD request to first mode report | 1.976 s | 1.981 s |
| DP activation to first mode report | 4.595 s | 4.318 s |

The difference was 277 ms across two lab runs. The trigger removed
only the remaining wait after the tunnel started. It did not change
the time the display controller needed after HPD. The log message
is a measurement aid and carries no guarantee of adapter readiness.

All 3,144 configuration trace entries were retained. The receiver
read completed 13 ms after HPD. All 30 short polling timeouts
preceded HPD. One FIFO indication at zero clocks preceded video.
The four maximum-rate replies and the active rate were 0x1e.
The tunnel and transmitter agreed on HBR3 ×4. The only mode was
5120×2160 at 71.998 Hz with uncompressed RGB10 PQ. Native EDID,
Type 1 metadata, GOOD link status and both camera patterns passed.
No AER or DART errors were observed.

### Separating the HPD request from the controller report

Eight direct captures on two kernel builds had the same ordering.
The earlier references to assertion meant the DCP report. The host
requested HPD much earlier. Relative to that request, the observed
ranges in milliseconds were as follows.

| Event | Earliest | Latest |
| --- | ---: | ---: |
| Display request returned success | −332.6 | −309.3 |
| Software HPD returned success | 1.1 | 1.8 |
| DPTX accepted rate | 1481.3 | 1488.9 |
| DPTX accepted four lanes | 1497.0 | 1502.0 |
| DCP reported HPD asserted | 1601.6 | 1654.3 |

An owner cannot use the accepted rate as a prerequisite for sending
HPD on this path. The existing 300 ms wait after the display request
ends before the observed rate and lane callbacks. Its necessity needs
a separate test. These times do not identify what the controller did
during the interval.

### Static path capacity checks

The separate **usb4/dp-static-budget** branch contains one change
on Gravity WIP_270-thunderbolt. It checks for zero remaining bandwidth
in the video direction before creating a new static tunnel. With
both adapters supporting HBR3 ×4, a mock capability exchange originally
advertised 25,920 Mb/s at zero available capacity. A positive limit
of just 1 Mb/s correctly failed. The new check rejects both cases.
Dynamic allocation can still start at zero on a supporting input.

The offline test checked 0 through 36,000 Mb/s in both directions
against the highest fitting legacy link payload. All 72,002 cases
passed with the change. ARM64 QEMU ran the Thunderbolt KUnit suite
with the maintainer's driver sources and the change (46 passed) and
the integration driver sources (48 passed). These are software
checks. The direct hardware run had ample capacity.

### Send HPD after a successful display request

On the preceding unplug, software HPD withdrawal returned after
634 ms and the crossbar released after 3.841 s. The cached EDID
cleared and no FIFO errors followed removal.

The guarded connection write returns only after validation, connection
and the display request have succeeded. The next direct attachment
omitted the additional 300 ms sleep. The harness checked both adapters,
timing, route ownership and the untrained input again before HPD.
The two 100 ms checks between arm and clock were unchanged.

| Interval | With sleep | Without sleep |
| --- | ---: | ---: |
| Display request success to host HPD request | 314 ms | 18 ms |
| Host HPD request to accepted transmitter rate | 1,489 ms | 1,489 ms |
| Host HPD request to controller hotplug report | 1,604 ms | 1,603 ms |
| DP activation to first mode report | 4.318 s | 4.100 s |

The direct comparison saved 296 ms in the targeted interval and
218 ms overall. The time before clock preparation varied between runs.
These intervals exclude cable discovery and include lab diagnostics.

The configuration trace retained 3,144 of 3,144 entries. All 27 short
receiver polling timeouts preceded the HPD request. The receiver read
completed 24 ms later. One FIFO indication with both clocks at zero
preceded video. The transmitter and adapters agreed on HBR3 ×4. The
first and only selection was uncompressed 5120×2160 at 71.998 Hz with
RGB10 PQ. The native EDID, GOOD link status, Type 1 metadata and both
camera patterns passed. No AER or DART errors were observed.

### Guarded startup without the two remaining readiness delays

The prior attachment released on physical removal. HPD withdrawal
returned at 620 ms and the crossbar disconnected at 3.726 s.
There were no FIFO messages after removal.

The next run omitted three 150 ms sleeps during inspection and two
100 ms sleeps between arming and clock setup. It kept all six input
checks, required the expected untrained state on every read and
retained the kernel's clock readiness polling. Paired timing samples
still used a 4 ms diagnostic interval. There was no retry.

| Interval | Prior run | State checks |
| --- | ---: | ---: |
| Inspection start to finish | 722 ms | 297 ms |
| Arm return to clock return | 239 ms | 37 ms |
| Host HPD request to accepted rate | 1,489 ms | 1,488 ms |
| Host HPD request to first mode report | 1,994 ms | 1,982 ms |
| DP activation to first mode report | 4.100 s | 3.490 s |

The total fell by 610 ms in this pair. Preparing the filtered AV
function trace alone took 520 ms in the new run. This is time spent
in the measurement harness. The overall figures exclude discovery
and end at the mode report, before camera confirmation.

All 3,102 configuration trace entries were retained. All 19 short
receiver waits preceded the HPD request. The read completed 17 ms
after it. One zero-clock FIFO indication preceded video. The four
maximum-rate replies, accepted rate and negotiated settings agreed
on HBR3 with four active lanes. The only selected mode was 5120×2160
at 71.998 Hz with uncompressed RGB10 PQ. Native EDID, Type 1 metadata,
GOOD link status and both camera patterns passed. No AER or DART
errors were observed. This was a same-session direct reconnect.

### For Humans — reconnect error paths and timing list ownership

Eight direct attachments on the same boot returned the requested
DPTX target. To exercise failures, a mock service varied the
validation and connection replies and injected transport errors.
Five bad replies originally reached the display request. All five
stopped after the native checks were shared. The replay covered
40,971 checks including native target encodings. There is no
evidence tying these bad replies to a physical dropout.

A separate userspace replay exercised the timing parser, property
handler and mode lookup with a mock host. LeakSanitizer reproduced
lost tables on sequential updates. With the replacement lock in
place, one writer cycled through 12 entries, one entry, an empty
list and an invalid object. Three readers queried a shared timing
during 4,096 updates. The address and undefined behavior sanitizers
reported no errors. A separate arm64 guest run passed under
ThreadSanitizer. This checks table access in the replay. Firmware
callbacks and DRM lock ordering still need an integrated test.

The four changes to rate handling, target checks, mode ownership
and exhausted paths built together on the private test base. All
48 Thunderbolt KUnit cases passed there. The direct reconnect
timings above were measured before those changes.

### For Humans — direct removal after the readiness test

The final direct unplug returned from software HPD withdrawal in
624 ms and disconnected the display crossbar in 3.829 s, measured
from the host switch unplug message. The cached EDID fell from 384
bytes to zero. The connector was disabled and unassigned, all nine
route power domains suspended and the original service state was
restored.

Across the four most recent direct removals with default DPTX
capability replies, withdrawal returned in 620–634 ms. Crossbar
release took 3.726–4.026 s. No FIFO errors were logged after any
of these four removals. The startup changes left a separate delay
of about three seconds between those two events. These tests removed
the USB4 peer itself. They do not cover removing a monitor while
a dock remains connected.

### For Humans — integrated reconnect build, detached baseline

The private kernel containing all four changes booted with the
same configuration as the preceding build. The installed files,
running build notes and previous kernel rollback matched. With the
external display absent, the cached connector was GOOD with no
assigned CRTC and no EDID. The crossbar was idle, all nine route
power domains were suspended and the refresh parameter was 30.
The optical check decoded 61 frames in memory and restored the
camera settings. These are preconditions for the attachment test.

On the first attach, distinguish the actual initial selection from
a later desktop color request. Check the accepted rate and lanes
independently against the negotiated transport. On a second attach
in the same boot, check for a fresh mode list, correct color and
timing selection, and any locking or modeset errors. A successful
reconnect alone cannot establish that a memory leak is absent.

### For Humans — first direct attachment on the integrated build

The observer retained all 3,144 trace entries and decoded 843
configuration records. The operator paused before display setup.
The times below start at the software HPD request and exclude that
pause, discovery and trace setup.

| Event | Elapsed |
| --- | ---: |
| DCP HPD assertion | 2,098 ms |
| AV service EDID call | 2,187 ms |
| First selection | 2,221 ms |
| First mode report | 2,434 ms |

Both directions of the USB4 link used two 20 Gb/s lanes. The four
maximum-rate replies, accepted rate and lane callbacks, and negotiated
adapter state agreed on HBR3 ×4. The native EDID had three valid
blocks. Cached link status was GOOD with no CRTC 36 ms before selection
and GOOD with an assigned CRTC afterward. The refresh guard stayed at
30. The initial selection was 5120×2160 at 71.998 Hz, RGB10 SDR.

The saved system BT.2100 profile differed from the live monitor
identity in one field. No saved layouts were changed. A temporary
desktop color request selected RGB10 PQ at the same timing with no
second HPD. The PQ selection to mode report took 276 ms. The nominal
25,477.5 Mb/s fits the 25,920 Mb/s payload without DSC. DRM exposed
Type 1 PQ metadata with zero mastering and content light values.

The camera distinguished both patterns in both modes. This verifies
visible updates. HDR luminance was unmeasured. No FIFO, AER or DART
errors were observed in the capture. Same-boot timing replacement
remains a separate test.

### For Humans — first removal on the integrated build

The kernel logged one DPTX FIFO interrupt during teardown. Relative
to the host switch unplug message, DP deactivation started at 1 ms,
the control channel stopped at 483 ms and the FIFO message appeared
at 485 ms. The userspace release routine entered at 516 ms and
software HPD withdrawal returned at 599 ms. These are log timestamps.
They place the message before the release request but do not identify
the cause of the interrupt.

The crossbar disconnected after 4.105 s. All nine route power domains
suspended. The cached connector was GOOD, disabled and unassigned,
with zero EDID bytes. Session and saved layout checks passed.

### For Humans — timing list replacement on a direct reconnect

The display returned in the same desktop session that had requested
PQ temporarily. The observer submitted no layout or color changes.
It retained all 3,154 configuration trace entries. The first and only
selection was 5120×2160 at 71.998 Hz, uncompressed full-range RGB10
PQ. The first attachment after login had selected SDR.

The filtered function trace recorded a call to enumerate_modes from
dcp_host_prop_end. These times start at the software HPD request.

| Event | Elapsed |
| --- | ---: |
| Timing parser entry | 2,196 ms |
| Hotplug worker | 2,214 ms |
| Mode query and native EDID copy | 2,216 ms |
| Atomic modeset entry | 2,261 ms |
| Firmware mode selection | 2,262 ms |
| Mode report | 2,474 ms |

The new timing parse started 18 ms before the hotplug worker.
This exercises the replacement path. The trace cannot measure
memory reclamation or rule out races. Cached link status was GOOD
48 ms before selection with no CRTC and GOOD again while enabled.

Both USB4 directions used two 20 Gb/s lanes. DPTX accepted HBR3 ×4
and the negotiated state matched. Native EDID, Type 1 PQ metadata
and both camera patterns passed. The refresh guard remained at 30.
One FIFO interrupt with both clocks zero appeared 502 ms after the
HPD request, before receiver capability completion. No further FIFO
interrupts, PCIe errors, DART faults or locking warnings appeared
during the check.

### For Humans — teardown after the same-session HDR reconnect

The automatic release watcher matched removal of the tunnel and its
domain. The following times are relative to the kernel reporting the
upstream switch unplugged.

| Event | Elapsed |
| --- | ---: |
| DP tunnel deactivation | 1.6 ms |
| Control channel stopped | 482 ms |
| Release handler entered | 520 ms |
| DCP reported disconnection | 609 ms |
| HPD withdrawal returned | 618 ms |
| Crossbar disconnected | 3,824 ms |

The connector was disabled and unassigned with GOOD cached link status
and no EDID. All nine power domains suspended. The watcher restored
the previous service state and the saved display profiles were unchanged.
No FIFO diagnostic occurred during this removal. The previous direct
unplug produced one before the release handler ran. These two observations
do not establish a cause or a fix.

### For Humans — combined clock preparation on the private ATC stack

The private Gravity build booted with automatic clock preparation
enabled. The NHI now receives the host input activation while the
receiver is pending. The first guarded request can prepare the input
and clock under one domain lock. The driver checks both adapters,
power, the route and the advertised rate again before the clock step.
Initial setup leaves pending input events and status untouched.

The software checks covered a canceled request followed by reuse
of the same input. The old reply was rejected and the new request
could complete once. All 50 Thunderbolt tests passed on this source.
The separate standalone CIO4 branch has an additional dock isolation
case and passed 51 tests in each QEMU configuration.

At boot the route was free and all nine power domains were suspended.
No external EDID or override was present and the refresh guard stayed
at 30. The next measurement needs a fresh physical attachment. Clock
preparation and preservation of pending events both changed since the
last live run, so a difference in startup time alone cannot establish
which change caused it.

### For Humans — distinguishing two host controllers

A direct attachment on the rear-left port produced the same domain
index and DP adapter pair as the front-left setup. The router reported
two 20 Gb/s lanes in each direction. The parent NHI and Type-C partner
identified the rear controller. All nine front-left power domains
remained suspended.

The observer timed out waiting for activation on the expected NHI.
It issued no source preparation or display request. The crossbar stayed
free and the receiver kept waiting. This run cannot evaluate the new
clock sequence. Domain index and adapter numbers alone are insufficient
to identify the host PHY. A multiport implementation needs to resolve
the source through the actual controller and its hardware bindings.

### For Humans — combined source preparation on a direct front-left link

The private ATC build completed a fresh attachment with one preparation
request. The trace retained all 3,146 entries. Both USB4 directions ran
at two lanes of 20 Gb/s. DPTX accepted HBR3 ×4 and the negotiated link
matched. The tunnel accounted for 25,920 Mb/s. The selected uncompressed
RGB10 timing uses a nominal 25,477.5 Mb/s including blanking.

The first selection was 5120×2160 at 71.998 Hz in SDR. A temporary
desktop color change selected BT.2100 PQ with the same 849.25 MHz
timing. There was one HPD assertion across both modes. The three native
EDID blocks passed checksum checks and the active connector had GOOD
link status. Type 1 PQ metadata was present with zero mastering and
content light levels. The saved profiles and 30 Hz guard were unchanged.

The early camera helper was missing, so the observer exited after
recording the first mode. Separate optical checks on the same attachment
confirmed both pattern orders in SDR and PQ. These checks establish
visible output after startup. They cannot establish time to first light
or exclude brief artifacts. Camera settings were restored after each run.

| Elapsed time in ms | Earlier split request | Combined request |
| --- | ---: | ---: |
| Before preparation to first clocked timing sample | 84.9 | 60.4 |
| AV trace setup start to software HPD request | 909.7 | 906.8 |
| HPD request to first mode report | 2,433.7 | 2,464.5 |
| AV trace setup start to first mode report | 3,343.4 | 3,371.3 |

The first row includes diagnostic reads. The two runs show no clear
overall speedup. Receiver capability polling logged 18 timeouts before
the HPD request and six more before completion at 508 ms after the
request. These were polls within one activation. No FIFO diagnostic,
PCIe error or DART fault appeared during the checks.

### For Humans — display engine ownership across crossbars

The running device tree exposes four external DCP mux consumers.
Each requests output 0 (the physical DP PHY) on its own crossbar.
The mux state selects a display stream. The output number and stream
number are separate fields.

| Consumer in the device tree | Crossbar | Output | Stream |
| --- | --- | ---: | ---: |
| HDMI-A | ATC3 | DPPHY | 0 |
| USB-C DP | ATC0 | DPPHY | 2 |
| USB-C DP | ATC1 | DPPHY | 4 |
| USB-C DP | ATC2 | DPPHY | 6 |
| Observed tunnel on the front left | ATC1 | DP IN 0 | 0 |

The last row comes from the cached crossbar selection during live PQ
output. It was the only active selection. The controller for stream 0
advertises HDMI-A, explaining the HDMI connector name in the desktop.
No physical HDMI cable was attached. This does not establish which
other stream and input combinations work.

The mux driver checks whether a stream is in use on the same crossbar.
That check alone cannot exclude another crossbar using the same stream.
Before enabling additional outputs, test shared stream ownership across
controllers. Exercise a pending tunnel versus physical output on the
same stream, independent streams on different controllers, and a late
disconnect after a new owner has acquired the stream. Keep the first
owner's video intact on conflict.

### For Humans — separate the time before and after receiver discovery

Replayed saved monotonic logs from two direct Dell starts and four
direct LG starts on the same boot. All six selected 5120 by 2160
at about 30 Hz. The timings differed, including the pixel clocks
of 347 and 341.8 MHz respectively. These were separate attachments.

| Elapsed time in ms | Dell, two starts | LG, four starts |
| --- | ---: | ---: |
| Software HPD return to reported DPRX completion | 34–35 | 5–49 |
| DPRX completion to tiled display hint call | 1446 | 1426–1503 |
| Linux handling the hint | 0.486–0.611 | 0.485–0.601 |
| Hint reply to next maximum rate query | 3005.391–3005.510 | 2.393–3.459 |
| Rate request to reported display HPD assertion | 124–129 | 117–121 |

The difference begins after the host replies to command 21 and
before the next command 7 on the same interface. The code names
command 21 as a tiled display hint and uses a generic reply.
No intervening group 0 callback appears on that interface. Neither
the callback name nor the round duration identifies the cause.
The trace does not cover downstream AUX traffic or establish a
connection to blackouts during steady video.

Use a complete filtered log from one DCP and attachment. The tool
checks the transaction tag, response status and order. Review trace
loss and clock alignment before comparing captures.

```sh
python3 -I usb4-notes/tools/dptx-window.py 1 < callback-events.log
```

A separate comparison found another interval worth tracking.
On the two most recent starts with the earlier readiness sequence,
DPRX completion was observed 15–23 ms after software HPD returned.
The next three starts with the newer builds took 507–551 ms.
Time from completion to the hint remained between 1424 and 1470 ms
across these five starts. The clock change was present only on the
last start. A completion log timestamps a host observation. It
cannot say exactly when the receiver became ready. Preserve the
existing receiver polling and clock sequence for the next comparison.

### For Humans — scope the lab PHY bypass before adding a second display

A local harness compiled the five PHY bypass call sites from the
lab DPTX driver with simulated services and PHY operations. A
two-lane native port reported two lanes, validated its PHY and
configured its rate. Enabling the global bypass for a different
transmitter changed that native reply to four lanes, skipped
validation and skipped rate configuration. The standalone PHY
case also skipped activation and deactivation.

In an isolated experiment, testing ownership of the calling service
at those five sites preserved the two-lane answer and configuration
calls. A different service on the same DCP did not inherit the
bypass. A stale release could not revoke a replacement generation.
This was a synchronous software model. The lab kernel still has a
global diagnostic switch. It cannot validate concurrent displays.

The crossbar branch protects stream selection. The controller
branch identifies the retiring activation. The DCP still needs an
owner before validation and the display request, through HPD and
until teardown completes. Its existing wake flag becomes active
only after HPD succeeds. Check physical connection, retirement and
shutdown under the lifecycle lock. Do not wait for firmware under
the Thunderbolt domain lock. A failed disconnect must keep the
stream unavailable until the previous output is known to be idle.

### For Humans — hardware validation order

1. Direct, one display. The next private build contains the crossbar
   reservation and activation-specific stop. Leave the previous
   clock path and PHY lookup in place. Require one request, native
   EDID, the expected negotiated lanes and rate, one cached owner,
   a good DRM link and a visible optical pattern. Check the first
   desktop mode and report any separate color change. On removal
   require the original owner to disappear exactly once.
2. Reconnect once with a fresh observer and generation. Require the
   same stream to be available again. Stop on a leaked reservation,
   a duplicate request or an error during release. Do not induce a
   conflict on working hardware. Simulated contention covers that case.
3. Verify the connector-based PHY lookup separately on a matching
   private stack. Check the expected host and PHY before preparation.
   For unmeasured ports observe enumeration only. A matching DP
   adapter number is insufficient authority to program clocks.
4. Dock, one display. Identify whether the display sits behind the
   dock or the dock is downstream of the display. Record the actual
   DP output, bottleneck direction, allocation and teardown. Keep
   storage out of hotplug trials. Earlier PCI hotplug polling results
   were specific to the temporary bus and IOMMU configuration.
5. When the other sink returns, compare AUX request and response
   timing across the hint-to-rate interval if a passive capture is
   available. For steady video, synchronize high-cadence optical
   evidence with an independent downstream lane, stream or receiver
   observation. Router ingress counts cannot establish pixel integrity.
   Repeat through the dock only after the direct comparison.
6. Exercise two outputs only after per-transmitter PHY handling and
   DCP ownership work together. Verify distinct stream owners,
   independent link parameters, total bandwidth and removal of either
   display while the other continues scanning out. Test resume after
   attach and release are both repeatable.

### For Humans — direct release before the stream reservation trial

On removal of the direct display, the control channel stopped 485 ms
after the switch unplug report. The original attachment watcher saw
both removal events and completed release once, 3.044 s after that
pair. Software HPD withdrawal returned success about 101 ms after
release entry. The crossbar reported DP IN 0 disconnected another
2.905 s later. The release path waits for DRM disconnect and disable
before dropping the route. The interval includes this wait and does
not measure crossbar programming time.

The cached EDID went from 384 bytes to empty. All nine power domains
suspended, the route became idle, PHY bypass cleared and the service
state was restored. No DART or AER error appeared during removal.
Use these intervals as a baseline for the next direct release.

### For Humans — first boot with shared stream protection

The private arm64 lab kernel booted with sibling stream reservation
and activation-specific stop together. Its hardware lookup and clock
sequence are unchanged. The separate CIO4 connector lookup remains
an offline change. The installed image, modules, rollback set and boot
entry matched the expected files.

Before attachment all four crossbars reported every output idle. The
internal panel was active, the external connectors disconnected and
the nine power domains suspended. PHY bypass was off. The desktop
layout was unchanged and there was no EDID override. The first
observer verified both USB4 configuration trace directions before
requesting a cable. This baseline does not exercise contention.

### For Humans — first direct attachment with stream reservation

The direct USB4 path used two 20 Gb/s lanes in each direction.
One crossbar output held the stream. The initial configuration
trace retained 3214 of 3214 records. One software HPD request led
to one assertion. The adapter reported HBR3 x4 and the transmitter
accepted the same rate and lane count. DRM reported a good link
at baseline, hotplug and scanout. The native EDID read preceded
mode selection and all three cached blocks passed checksum checks.

The first mode was uncompressed RGB10 SDR at 5120x2160, 71.998 Hz.
A separate temporary desktop color change produced BT.2100 PQ with
type 1 metadata at identical timing. The camera detected both test
patterns in both modes. This checks visible updates independently
of the metadata. The saved desktop layout stayed unchanged.

The receiver capability read completed 535 ms after HPD returned.
Of 25 timeout messages, 18 preceded that return and seven followed
it. The hint reply preceded the next maximum rate call by 2.498 ms.
The first firmware mode report came 2442 ms after the HPD request.
These intervals describe one successful startup.

The original fault check rejected a discovery scan 3.2 ms before
tunnel activation. Its shorter capture window started on a whole
second boundary. The full journal showed both expected port scans
before the only activation, with no later disconnect, FIFO error,
AER or DART error. Check the actual order before accepting scans in
overlapping windows. Reject duplicate scans and late link loss.

### For Humans — removal with shared stream protection

The original observer matched one DP and domain removal. The route
released once. All four crossbars reported idle outputs and no held
selection. Cached EDID cleared, all nine power domains suspended and
the service state returned to its baseline. No AER or DART error
appeared. Reuse of the stream requires a separate attachment.

Times in milliseconds from the host switch unplug report on the two
direct runs, with the same clock and PHY lookup paths.

| Event | Previous build | With reservation |
| --- | ---: | ---: |
| Control channel stopped | 484.938 | 483.169 |
| DPTX FIFO diagnostic | 487.306 | 484.814 |
| Release routine entered | 523.128 | 517.695 |
| HPD removal reported | 532.640 | 526.580 |
| Software HPD withdrawal returned | 623.893 | 592.970 |
| Crossbar disconnected | 3528.453 | 3497.824 |

Both FIFO messages followed channel shutdown and preceded the
userspace release routine by over 32 ms. This ordering rules out
the later software HPD withdrawal as the trigger for those messages.
The observations leave the hardware cause open. Keep teardown
diagnostics separate from errors during active video.

### For Humans — stream reuse on the same boot

After release a new domain and both new router objects appeared.
A fresh observer captured 3098 of 3098 trace records. The same
crossbar output acquired the original stream again. Each attachment
had a single software HPD request. All four maximum rate replies
agreed and the transmitter accepted HBR3 on four lanes again. The
USB4 link ran at two 20 Gb/s lanes per direction. Ingress traffic
increased and DRM reported a good link through hotplug and scanout.

The first and only selection on reconnect was 5120x2160 at 71.998 Hz,
uncompressed RGB10 PQ. Native EDID preceded selection. KMS reported
type 1 metadata. The earlier temporary desktop color change occurred
in the same session. A fresh login could make a different selection.

A missing output directory stopped the observer after the KMS check.
Separate checks of the existing connection confirmed the firmware
mode and both camera patterns. There was no further activation or
color request. The camera establishes visible updates only.

One FIFO diagnostic with both clocks reported as zero appeared
501 ms after the software HPD call returned, 2 ms before the receiver
capability completion message. The first firmware mode report was
1963 ms after that diagnostic. No further FIFO message appeared
during the video check. The hint reply to rate query interval was
2.442 ms, close to the first attachment's 2.498 ms.

This exercises release and reuse on one route. Simultaneous
outputs and the connector-based PHY lookup remain separate tests.

### For Humans — connector lookup candidate before hardware testing

The combined ATC lab driver now has an offline candidate using the
same reciprocal graph helper as the standalone CIO4 topic. The host
passes its ACIO node. The driver follows the Thunderbolt endpoint
to the USB-C connector, then the SuperSpeed endpoint to the PHY.
It checks the bound driver, hardware revision and both resources
before using the existing power and mode checks. The known host
restriction remains in place for this clock and DP input setup.

The running Linux device tree showed three distinct connector and
PHY pairs. Only the measured host met the candidate resource checks.
An offline test of the extracted predicate accepted both the board
sizes and exact minimum sizes. It rejected 128 single-bit address
changes and six invalid resource or device cases.

The arm64 image built with the previous configuration and identical
board device tree. An offline packaging check verified the embedded
kernel image and module inventory. The observer now creates a new
log directory on the first PQ path. A test of the shell branch
covered SDR, PQ, stale logs, unknown metadata and validation failure.

The next hardware check is a direct attachment with unchanged
timing, route and display. Verify the expected PHY before the
request, then compare the first mode, stream owner and release.

### For Humans — second removal after stream reuse

The original reconnect observer matched one tunnel and domain loss.
The control channel stopped 479 ms after switch unplug. Release
began at 525 ms, software HPD withdrawal returned at 627 ms and
the crossbar disconnected at 3733 ms. This removal had no FIFO
message. The earlier zero-clock indication occurred before video.

All four crossbars returned to idle. The cached EDID cleared and
the connector was disabled. All nine power domains suspended and
the service state was restored. No AER or DART error appeared.

Both attachment generations released successfully on the same
boot. The FIFO indication after channel shutdown on the first
removal did not recur on the second. Neither observation establishes
whether faster notification of the display driver would prevent it.

### For Humans — direct display with connector-based PHY lookup

The private kernel booted with the combined ATC lookup. The installed
files, previous kernel rollback and boot entry passed verification.
All four crossbars were idle before attachment. The Linux device tree
had three distinct reciprocal connector and PHY pairs. Only the
front-left pair met the measured resource checks.

The first attachment completed with one tunnel activation, one
software HPD request and one cached stream selection. The observer
retained all 3208 trace records. USB4 ran two 20 Gb/s lanes in each
direction. The transmitter accepted HBR3 on four lanes and the
adapter agreed. The native EDID read preceded mode selection. All
three cached EDID blocks passed checksum checks. DRM link status
remained good at baseline, hotplug and scanout.

| Interval in milliseconds | Previous first attach | New lookup |
| --- | ---: | ---: |
| HPD return to receiver capability completion | 535.0 | 505.0 |
| Hint reply to next maximum rate call | 2.498 | 2.380 |
| Software HPD request to firmware mode report | 2442 | 2439 |

These are individual samples. There were 25 receiver polling timeout
messages before completion, 19 before the software HPD call returned
and six after. No FIFO, AER or DART error appeared during the checks.

The first mode was uncompressed RGB10 SDR at 5120x2160, 71.998 Hz.
The saved system HDR profile differed from the live identity in one
field. A temporary desktop color request selected BT.2100 PQ with
type 1 metadata at identical timing. Both camera patterns were visible
in both modes. The saved layouts and refresh guard stayed unchanged.

This validates one direct route on the combined driver. The clock
sequence still has a host restriction and the diagnostic PHY bypass
is still global. No other controller or simultaneous output was tested.

### For Humans — localize the half-second startup difference

Compared 14 saved direct LG starts on five private builds. The
earlier group has eight starts on build 35. The later group has
two on 36, one on 38, two on 39 and one on 40. These are observations
across boots. Several changes separate the groups.

Each window contained one successful software HPD assertion and
one receiver capability completion within the same activation.
To compare independent host observations, match the DCP AV device
announcement in the kernel journal with the AV service initializer
in the function trace. Use the first group 0 command 21 after HPD
and the EDID service call before the first mode selection. Use
monotonic time throughout. The table gives medians in milliseconds.

| Interval | Earlier | Later |
| --- | ---: | ---: |
| Software HPD request to return | 1.61 | 1.06 |
| HPD return to AV device announcement | 15.23 | 515.02 |
| HPD return to receiver completion log | 20.50 | 521.01 |
| AV device announcement to AV service initialization | 5.44 | 5.21 |
| AV service initialization to command 21 | 1456.83 | 1456.01 |
| AV service initialization to EDID service call | 1707.91 | 1671.73 |

The two rows starting at HPD return overlap. Do not add them.
The receiver completion log preceded the AV device announcement
on five starts and followed it on nine. The signed difference
ranged from -12.27 to +35.57 ms. Both orders occurred in both
groups. The host completion log cannot be a required predecessor
of the AV device announcement.

All six later AV device announcements fell within 514.99 to
515.43 ms of HPD return. This includes the first two starts before
the clock change and five before the new PHY lookup. The delay
is already visible before mode enumeration or color selection.
The data do not identify the event that starts the extra wait.

For the next timing experiment keep receiver polling unchanged.
Correlate the first downstream AUX transaction and response with
the software HPD return and the AV device announcement. This can
distinguish a late first request from an early request followed
by a long response or retry interval. A receiver completion log
alone cannot resolve those cases.

### For Humans — direct removal with connector-based PHY lookup

One tunnel and domain loss triggered one release. The watcher
finished release 3.849 s after the event pair. The cached EDID
cleared, all four crossbars were idle and the nine power domains
suspended. PHY bypass cleared and the previous service state was
restored. The internal display remained enabled.

There was one FIFO interrupt 479.667 ms after switch unplug,
1.775 ms after control channel shutdown. None appeared during
active video. No AER or DART error appeared across the attachment.

The original analysis missed the last crossbar message. The journal
received it 0.269 ms after the release helper exited. Using that exit
as a journal cutoff can discard a real event. Kernel source times
can also have an offset from userspace monotonic time. Compare
kernel events to each other and measure watcher intervals separately.

The table recomputes four removals using kernel source timestamps
only. Values are in ms. The first three columns are consecutive
intervals starting with the host switch unplug report.

| Build and run | To hotplug | To disable | To idle | Total |
| --- | ---: | ---: | ---: | ---: |
| 38 first | 613.779 | 2848.993 | 65.625 | 3528.397 |
| 39 first | 584.451 | 2859.698 | 53.976 | 3498.125 |
| 39 reconnect | 618.561 | 3063.063 | 51.627 | 3733.251 |
| 40 first | 609.992 | 3711.544 | 4.841 | 4326.377 |

Hotplug marks the disconnected DCP worker before it calls the
DRM hotplug helper. Disable marks the external keepalive message
in dcp_poweroff() during atomic disable. Idle marks the crossbar
disconnect message. The last interval includes the observer's wait
for a disabled connector. These intervals do not measure PHY or
crossbar programming time in isolation.

The largest interval lies between the hotplug worker and atomic
disable. To split it, timestamp the DRM notification, the first
request to disable the affected CRTC and the start of that commit.
Keep the route reserved until disconnect and disable are confirmed.
One sample on build 40 cannot attribute a slowdown to the lookup.

For offline replay, pass one complete, filtered kernel journal JSON
window to usb4-notes/tools/dp-release.py on standard input. Include
one host, one DCP and one crossbar, from DP activation through
disconnect. Retain the boot ID, transport, message and kernel source
monotonic timestamp fields. The tool prints only intervals.

### For Humans — reusing the connector path after release

The second direct attachment on build 40 acquired the same stream.
The domain and both router objects changed. A fresh observer retained
3148 of 3148 trace records. There was one DP tunnel activation.
The transmitter accepted HBR3 x4 and the USB4 link ran two 20 Gb/s
lanes in each direction. The three native EDID blocks passed checksum
checks and DRM link status was good through hotplug and scanout.

The first and only selected mode was 5120x2160 at 71.998 Hz,
uncompressed RGB10 with BT.2100 PQ and type 1 metadata. Both camera
patterns were detected. The first PQ validation path completed without
a further layout request. The session still had the earlier temporary
color choice. This result does not establish the first login default.

One FIFO message with both clocks reported as zero appeared 501 ms
after software HPD returned. The receiver completion log followed
4 ms later. AV service initialization came 520 ms after HPD return,
and the hint reply preceded the next rate query by 2.445 ms.
The FIFO message preceded the first firmware mode report by 1.98 s.

### For Humans — locating the wait for atomic disable

The second removal on build 40 released the route once. All four
crossbars were idle, all nine power domains suspended and the
internal display stayed enabled. No FIFO message occurred during
removal. The watcher took 3.233 s after the paired removal events.
Kernel source timestamps put crossbar disconnect 3.716 s after
switch unplug. These intervals have different starting points.

A separate filtered function trace retained 3752 entries without
overrun. Times below are ms from entry to the disconnected DCP
hotplug worker on that trace's monotonic clock.

| Function entry | Time |
| --- | ---: |
| DRM connector hotplug helper | 0.007 |
| DRM sysfs hotplug helper | 0.007 |
| DRM client notification | 0.039 |
| First group of ten connector queries | 1.438–1.517 |
| Second group of ten connector queries | 3033.264–3033.359 |
| First CRTC mode property setter | 3058.997 |
| Blocking atomic commit | 3059.011 |
| Apple CRTC disable and DCP poweroff | 3059.727 |

The first connector query followed sysfs notification by 1.431 ms.
The blocking commit preceded Apple disable by just 0.716 ms.
There were also 51 nonblocking commits in this interval. The trace
retained no caller identities or object arguments. Individual queries
and commits cannot be assigned to an output from the trace alone.

The observed pause closely matches the desktop's disconnect policy.
[Mutter 50.6][disconnect-policy] defers a newly disconnected connector
and checks again after a three-second GLib timer. [GLib 2.88.4][timer]
aligns seconds timers to a shared phase. Using a local unscheduled
timer to measure the phase, all ten initial query timestamps predict
the same deadline. The second group started 95 microseconds after
that deadline. Across five releases, applying the same phase to
journal receipt times put the disable log 19.5–27.6 ms after the
predicted deadline. The four older estimates assume a common timer
phase. Only the last run measured connector queries directly.

Keep the physical disconnect, DRM notification and safe reuse of
the stream separate. The kernel must tolerate reattachment while a
compositor still holds the old CRTC active. A fixed sleep or early
route release would couple the driver to one desktop's policy.
This measurement only covers removal. It cannot explain the earlier
startup delay or video glitches while a display is connected.

[disconnect-policy]: https://github.com/GNOME/mutter/blob/50.6/src/backends/native/meta-kms-connector.c#L1054-L1182
[timer]: https://github.com/GNOME/glib/blob/2.88.4/glib/gmain.c#L4947-L4986

### For Humans — simulated reattachment during delayed disable

Exercised the lab release function and its kernel event parser in a
temporary tree with a simulated clock. After HPD withdrawal the model
reported disconnected but enabled until the selected disable time.
It used the five measured delays rounded to milliseconds, two timer
bounds, and the 10 s polling limit and one millisecond beyond it.

All eight in-window cases waited for disable before clearing the
route. The overrun left the route held. For each measured delay we
also injected one of three changes at each 100 ms poll through the
first observation of disable, inclusive.

- A replacement domain was present at the final topology check.
- A partner appeared and disappeared, leaving only queued events.
- The old DP input was activated with a different sink.

All 474 injections stopped cleanup before either route release or
PHY bypass reset. None recorded a completed release. This checks the
lab guard with delivered events. It does not cover an event arriving
between a check and a write, or demonstrate recovery on hardware.
The driver still needs to distinguish a pending disable belonging to
an old stream from a valid operation on its replacement.

### For Humans — checking mode ownership on port reuse

Both build 40 disconnect notifications reported twelve cached modes
and an invalid current mode. EDID cleared on unplug. The mode count
does not identify the table or prove stale modes reached hardware.

To isolate the selection rule, an offline harness compiled the lab
dcp_tunnel_color() with a mocked bandwidth check and no concurrency.
It offered two tables with matching timings and different SDR and HDR
color IDs. The old table was rejected with the port cleared, with a
different port, and with link information reset. After restoring a
valid link on the original port, the helper accepted the old IDs if
given that table. It also accepted the fresh IDs. Checking an extra
attachment generation in the model rejected both old IDs and kept the
fresh ones. This establishes a limitation of the helper in isolation.
It does not show whether firmware or DRM admits this ordering.

Before enabling rapid reuse, track the order of table receipt, HPD,
link updates and atomic selection across attachments. Test a delayed
table, replacement during selection and a failed HPD request. Any
generation check must cover the table as a whole and copied modes.
Tagging late callbacks with the current generation alone could still
misidentify replies. Keep ordinary link retraining distinct from a
new attachment.

### For Humans — transmitter ownership before hardware validation

Private build 41 includes the timing generation and per-service PHY
changes. The existing single-output lab hook acquires the transmitter
before validation. It checks for a native claim, pending scanout or
an unfinished DRM hardware commit. After HPD withdrawal it retains
the service until scanout is disabled. The global PHY diagnostic
stays off. Native outputs can continue using their own PHY callbacks.

Offline checks used extracted driver functions with simulated I/O.

- The parser and table replacement path handled 4,096 replacements
  with three concurrent lookup threads under ASan and UBSan. A table
  crossing a detach and reconnect was discarded. A copied old mode
  failed before submission, while the current mode could be submitted
  and receive a new table inside the simulated firmware call.
- Across 51 command and ownership checks, a two-lane native port kept
  its lane count and PHY operations while a different service used a
  tunnel. This also held for two services sharing one display engine.
  Failed HPD withdrawal, unfinished disable, duplicate requests and
  stale release commands did not free an active owner.
- The separate lab release watcher passed 483 simulated timing and
  replacement cases. Six more cases exercised pending hardware commit,
  ownership changes and I/O errors. Only the ownership drop can retry
  on a busy result. HPD and route writes stayed single-shot.

The private EFI payload, signed module inventory, embedded modules
and rollback copy were verified offline. The next direct test should
check the first mode, native EDID, negotiated link, visible output and
release with the global PHY diagnostic still off. The host cannot
attribute a firmware transfer that begins entirely after a transition
to an earlier request without additional evidence. Rapid reuse and
simultaneous displays remain unverified on hardware.

### For Humans — two transmitter claims on build 41

Two consecutive direct attachments and releases succeeded on one
boot with the global PHY bypass off and the diagnostic cap at 30.
The display cable stayed in place. Cycling monitor power caused
real USB4 removal and rediscovery. Each display test used a new
observer, attachment generation and transmitter claim.

At boot with monitor power off, Linux had registered a Type-C
partner without Power Delivery. All nine controller and PHY power
domains were suspended and there was no USB4 domain. A separate
passive check observed partner replacement, a PD contract and a
direct USB4 display on power-up. Power-off removed the partner and
domain. That check did not request video. Its configuration trace
overran, so only the separate device observations are used here.

| Direct test | First attachment | Reconnect |
| --- | ---: | ---: |
| Configuration records retained | 2934/2934 | 2904/2904 |
| First selection | RGB10 SDR | RGB10 PQ |
| Timing enumeration after HPD entry, ms | 2170.279 | 2201.596 |
| First atomic modeset after HPD entry, ms | 2236.141 | 2263.482 |
| Crossbar idle after switch loss, ms | 4007.126 | 4403.851 |

Both selected uncompressed 5120×2160 at 71.998 Hz, HBR3 ×4, with
two 20 Gb/s USB4 lanes in each direction. The three native EDID
blocks passed checksum checks. The first attachment used a separate
temporary desktop color change to BT.2100 PQ at identical timing.
The reconnect inherited this session choice. There was no second
color request on reconnect. DRM reported type 1 PQ metadata and
a good link. Optical patterns confirmed picture changes in SDR and
PQ, without measuring luminance or certifying HDR reproduction.

Each withdrawal cleared 384 EDID bytes, released the transmitter,
left four crossbars idle and returned nine power domains to suspend.
No AER or DART error was seen. No FIFO warning was observed during
steady video. One occurred 477.893 ms after the first switch loss,
1.586 ms after the control-channel stop log. On reconnect one
zero-clock FIFO warning appeared 501.074 ms after HPD returned,
before the first mode. There was none on the second withdrawal.

A filtered function trace of the second removal put entry to the
Apple source callback 472.435 ms before control-channel stop entry
and 514.281 ms before the software HPD call. Atomic disable followed
the DCP hotplug worker by 3723.464 ms. These are entry intervals
within one trace. The function names do not carry object IDs.

The source callback is a candidate for queueing earlier withdrawal
outside the domain lock. Keep the reservation until disable completes.
Neither cycle tested overlapping attachments or simultaneous outputs.

### For Developers — separating switch loss from source retirement

On the second removal 469.915 ms elapsed from the Apple source
callback to Type-C partner unregister. Control-channel stop followed
2.520 ms later and the HPD call another 41.846 ms later. Most of
the measured 514 ms interval precedes partner unregister. Speeding
up the existing watcher after domain removal would miss that part.
The separate 3723 ms wait for atomic disable would still need its
own measurement. Neither interval establishes a FIFO fault cause.

In the lab tree, tb_handle_hotplug marks the remote switch unplugged
before tb_free_invalid_tunnels checks paths. This is a place to
identify loss of a particular route. The common tb_dp_source_stop
callback alone lacks that information. The same callback runs on
DP resource loss, failed bandwidth reads and suspend teardown.
tb_stop even retires the source for an active tunnel it leaves intact.

For a first experiment, record switch loss for the affected source
under the domain lock. Keep other retirement reasons separate. Pair
the connection manager activation ID with the transmitter claim
when binding the route. The two counters have independent origins.
Copy IDs into work queued outside the critical path, without retaining
a borrowed port pointer. Revalidate the pair before lowering HPD.
A late event for a previous route must leave its successor alone.
Keep the transmitter reserved through disconnect and DRM hw_done.

Before a live change, exercise duplicate loss, stale work after
replacement, suspend and shutdown with a retained tunnel. Compare
the matched loss time, HPD call and disable completion separately
on the next instrumented test.

The build 41 source and transmitter guards were also exercised
offline over 256 sequential replacements with distinct activation
and claim counters, stubbed I/O and address and undefined behavior
sanitizers. An old stop preserved the current source. A stale HPD
withdrawal returned ESTALE. A duplicate withdrawal after a successful
low returned EINVAL without a second firmware call. Release and new
claim both stayed blocked while hardware completion was pending.

The first harness expectation for a stale release during active
scanout was wrong. The driver checks busy state before comparing
release IDs, so that case returns EBUSY. The current claim survived.
Revalidate ownership before retrying a busy release. These checks
cover the existing guards independently. They do not exercise an
integrated worker, parallel execution or real firmware.

### For Developers — build 42 withdrawal experiment

The companion Thunderbolt change on usb4/cio4-dp-gravity-lab
(3e1a84b56940) gives each live source an optional work item. The
lab client on usb4/dp-integration-lab (7c6fe28acab8) can now bind
one source activation to an existing transmitter claim after video
has been confirmed. The lab controller supplies the association.
Automatic route discovery and arbitration remain open work.

Only a live switch unplug through a port on the invalidated path
queues the work. Domain shutdown, suspend cleanup and other source
retirements remove the subscription silently. The worker checks the
current claim and port again under display locks. Cleanup and the
worker share a single withdrawal result. A failed firmware request
keeps ownership and requires investigation. The existing hotplug
observer still handles route cleanup and the final claim release.

The private build linked both halves with the previous configuration.
The Thunderbolt KUnit objects compiled separately with test support
enabled. KUnit has not run on the target. A host harness compiled
the watch, source lifetime and display command functions with stubbed
I/O and pthread workers under address and undefined behavior sanitizers.
It passed 5,305 checks with 512 replacements and an injected failed
withdrawal. A separate run exercised 256 concurrent source loss and
consumer removal races. These simulations cannot validate kernel
workqueue scheduling, suspend ordering or firmware behavior.

For the first hardware trial, verify the same activation before
preparation and after video, subscribe once, then observe removal.
Require one firmware HPD call after worker entry and before ordinary
cleanup, a successful reply, and eventual disable and release. Measure
against control-channel stop separately from the delay to atomic
disable. A successful fallback alone cannot establish an improvement.
No build 42 hardware result is available yet.

### For Humans — first watched withdrawal on build 42

The first direct run reached uncompressed 5120×2160 at 71.998 Hz,
RGB10, HBR3 ×4. USB4 used two 20 Gb/s lanes in each direction.
All three EDID blocks passed checksums. The first modeset was SDR.
A temporary BT.2100 PQ selection kept the same timing and reported
type 1 HDR metadata. The camera detected both patterns in both modes
and restored its settings. No FIFO, PCIe AER or DART error was
observed during this attachment or removal.

With monitor power off at boot, the front port still showed a
partner without a PD contract or online supply. A separate passive
check saw that partner replaced on power-up and removed on power-off.
This retained all 42,934 filtered configuration records. The fresh
video run retained all 3,136 of its records.

The observer matched the same connection manager activation before
preparation and after the first modeset. After validating video it
subscribed the matching transmitter claim. On switch loss, the kernel
worker withdrew HPD once. Firmware returned success. The connector had
zero cached EDID bytes by the time ordinary cleanup began. The route
remained reserved until display disable. All four crossbars returned
to idle and nine power domains suspended.

| Kernel source time from switch loss, ms | 41 first | 41 reconnect | 42 watched |
| --- | ---: | ---: | ---: |
| Firmware logs HPD removal | 527.613 | 516.397 | 2.070 |
| DCP hotplug work | 592.575 | 588.555 | 87.303 |
| HPD call returns | 601.356 | 597.623 | 95.813 |
| Control channel stopped | 476.307 | 473.164 | 480.359 |
| DCP poweroff path | 3930.087 | 4312.024 | 3771.908 |
| Crossbar idle | 4007.126 | 4403.851 | 3834.233 |

The 23-entry function trace measured 5 microseconds from worker
entry to the only HPD call. That call started 479.752 ms before
control stop and 528.236 ms before the first userspace cleanup
command. Atomic disable followed DCP hotplug work by 3684.599 ms.
On the journal receipt clock, the disable message arrived 19.530 ms
after the estimated desktop recheck deadline. See the timer analysis
above. A single watched run establishes the changed order. It cannot
predict total release time or establish that FIFO errors are resolved.

The source lifetime and rate tests passed in a 50-test Thunderbolt
KUnit run on a four-CPU emulated arm64 machine with lock checking.
The guest exercises the connection manager independently of the Mac.

### For Humans — preparing the original activation on build 43

Build 42 read the host activation ID before preparation, then sent
a separate request that sampled the current ID inside the driver.
A replacement in that interval could select the wrong tunnel. A
later ID check could detect the change only after the PHY operation.
Subscription to loss also happened after the video checks. This is
a race identified by inspection. No physical failure has been
attributed to it.

The new lab command pairs the claimed transmitter with the original
activation before the crossbar is selected. The companion Thunderbolt
change in usb4/cio4-dp-gravity-lab resolves that ID again under the
domain lock. A successful preparation installs loss work before
the lock is released. The scoped test requires both changes.
No monitor identity, timing or link-rate policy selects this path.

The display driver checks the subscription before validation, connect,
request and HPD assertion. It holds the display lifecycle and HPD
locks while advancing. A firmware request can still be in progress at
unplug. Withdrawal waits for that result without holding a Thunderbolt
lock. If the request succeeded and HPD was never asserted, withdrawal
releases the display request. The active path still withdraws HPD once.
A failed withdrawal keeps the claim and returns the same error to
later cleanup. The normal path waits for scanout disable and hardware
completion before releasing the claim.

A local harness compiled the source and transmitter functions with
stubbed I/O and pthread workers under address and undefined behavior
sanitizers. It passed 5,623 command checks. The scenarios included
64 forced replacements between the domain reference and lock,
physical loss before validation and inside each firmware operation,
512 replacement cycles and 256 concurrent removal races. The stale
requests never entered the simulated PHY hook. Injection of a failed
HPD withdrawal and a failed pre-HPD release retained ownership without
a second firmware call.

The private kernel built with the previous configuration. An arm64
guest with lock checking passed all 50 Thunderbolt tests. The
standalone Gravity CIO4 tree passed 51 with KASAN and lock checking.
Neither guest exercises the physical link or Apple display firmware.

For the next direct hardware test, require a single connection manager
preparation, host preparation, display request and HPD call in order.
Check the first mode, fresh EDID, link parameters, video and removal
as on build 42. The removal observer only verifies the earlier binding.
It must not register a second time. The hardware result is pending.

### For Humans — direct hardware result on build 43

The activation selected before preparation still owned the display
after modesetting. Both the connection manager and host preparation
functions ran once. The firmware display request followed the first
function entry by 57.165 ms and the only HPD assertion by 75.293 ms.
No loss worker ran during startup. The clock path and subscription
shared one operation. Userspace still selected the crossbar.

The receiver negotiated HBR3 ×4. The USB4 link used two 20 Gb/s
lanes each way. All three native EDID blocks passed checksums. The
first modeset was uncompressed RGB10 SDR at 5120×2160, 71.998 Hz.
The mode report arrived 2452.390 ms after the software HPD request.
The only subsequent change selected BT.2100 PQ temporarily and
retained the same timing. KMS reported type 1 HDR metadata. The
camera detected both test patterns in both modes and restored its
settings. These checks establish visible output and signaling.
They do not measure luminance or rule out transient artifacts.

A separate passive observation before this attempt recorded replacement
of the powered-off partner without a PD contract on power-up and
complete removal on power-off. It retained 25,274 of 25,274 filtered
records. The direct video trial retained 3,138 of 3,138.

On removal the worker entered 2 microseconds before the single HPD
withdrawal call. That call preceded control-channel stop by 479.491 ms
and normal cleanup by 521.851 ms in the function trace. Firmware
returned success. The kernel source timestamps put the return 80.719
ms after switch loss and crossbar release at 2926.928 ms. All four
crossbars were idle and nine power domains suspended. No FIFO, AER
or DART error appeared during this trial.

Atomic disable followed the DCP hotplug worker by 2837.146 ms.
On the journal receipt clock the disable message followed the
estimated desktop timer deadline by 21.524 ms. The corresponding
residual on build 42 was 19.530 ms. The timer phase can account
for most of the difference in total teardown time. This test did
not exercise a physical unplug during the preparation request.

### For Humans — kernel crossbar ownership in build 44

The direct test previously set a mux through a separate debug write
after preparing the host and cleared it before releasing the claim.
A delayed write could select the wrong activation. The lab consumer
now asks for the host connector and input during preparation, then
resolves the mux outside the USB4 domain lock. This requires the
matching host wiring change on usb4/cio4-dp-gravity-lab.

Two different parts of the wiring matter. The connector's native
display path identifies the target crossbar. The engine that owns
the transmitter supplies the stream number. In the live device tree
the native route at the test connector uses stream 4. The claimed
engine supplies stream 0. The selection uses neither a display name
nor an EDID match. The tested host input and the available transmitter
are still restricted by the lab implementation.

Require reciprocal wiring, matching connector and PHY references,
and a shared T6040 display fabric. A try-select avoids waiting on a
busy output. Recheck the activation before and after selection. A
failed lookup or conflict cannot authorize a firmware request. A
lost activation after selection unwinds the unused route. On normal
removal, retain the mux until the withdrawing owner has an idle CRTC
and hardware completion. Deselect consumes the mux lock even on
failure, so remember errors and keep the claim. Component removal
has a separate cleanup point after firmware shutdown.

The static board audit found 18 assigned paths and six without a
native display link among 24 enabled controllers in nine configurations.
The three remaining controllers were disabled. A static assignment
does not imply that an engine is enabled at runtime. All three native
paths on the lab machine were enabled in its live Linux tree.

An arm64 guest with KASAN and lockdep passed 50 Thunderbolt and four
crossbar cases. A local guest fixture exercised the lookup with three
valid and 21 invalid synthetic paths. It exposed missing checks for a
disabled port, an ambiguous endpoint and a broken reverse lane link.
All 24 cases passed after the checks were added. The separate Gravity
host build passed 51 Thunderbolt and the same four mux cases.

A local harness ran the preparation, claim and loss paths against
simulated providers. It exercised loss during lookup, selection and
firmware calls, busy outputs, hardware completion, stale owners,
teardown races and failed deselection. It recorded one release for
each of 783 successful selections. One additional selection failed
with a simulated conflict and caused no deselect by the consumer.

Hardware validation is pending. Check one host preparation, crossbar
lookup and kernel selection before the display request and HPD. The
debug owner mask must remain clear. Verify native EDID, first mode,
visible output and link health, then one kernel deselect during the
matching claim release after atomic disable. Keep the generic display
and dock coverage separate from results on one direct route.

### For Humans — first kernel-owned crossbar on build 44

The direct test passed. The display path made no userspace route
writes. The selected output carried stream 0 with the debug owner
mask clear. The activation and transmitter owner matched before
and after preparation. The startup trace contained these entries
once each, relative to the start of connection manager preparation.

| Operation | Elapsed time (ms) |
| --- | ---: |
| Connection manager preparation | 0.000 |
| Host preparation | 0.002 |
| Crossbar lookup | 2.361 |
| Mux try-select | 2.392 |
| Firmware display request | 34.261 |
| Software HPD assertion | 77.274 |

No loss worker ran during startup. Both USB4 directions used two
20 Gb/s lanes. The receiver accepted HBR3 ×4. Three native EDID
blocks passed their checksums. The first selection used 5120×2160
at 71.998 Hz, uncompressed RGB10 SDR. A single temporary desktop
change selected BT.2100 PQ at the same timing. KMS reported type 1
metadata. A camera distinguished both test patterns in each mode
and its previous settings were restored. This establishes visible
output and signaling. Luminance and transient defects remain untested.

On removal the loss worker entered 3 microseconds before the only
HPD withdrawal call. Normal cleanup followed that call by 522.117 ms.
The firmware call returned success. Atomic disable began 3073.837 ms
after the DCP hotplug worker. The one mux deselect from the owner
release path followed disable entry by 72.199 ms. On the kernel
message clock, HPD removal, withdrawal return and crossbar idle
followed switch loss by 2.052, 90.028 and 3227.347 ms respectively.

The disable message arrived 23.519 ms after the estimated desktop
timer deadline on the journal receipt clock. The delay to disable
still dominates the total. The direct trace retained 3192 of 3192
records. A separate passive powered-off partner check retained
25956 of 25956. No FIFO, AER or DART errors were observed. All
four crossbars returned to idle and nine power domains suspended.

The test exercised a single direct route. Transmitter ownership,
the target commands, HPD assertion and final release still depended
on a coordinator. Rapid reuse, other ports and docks remain open.

### For Humans — one display request per source activation

On build 44 the caller supplied the firmware target separately from
the source identifier. Even after a successful mux selection, the
caller could supply the wrong target. The interval between mux
selection and the display request was 31.869 ms on one attachment.

Build 45 takes only the activation identifier for the scoped start
operation. The connector's native display device supplies the PHY
number and optional die. The claiming DCP still supplies the stream.
Only DP IN 0 has a known core mapping. The two firmware command words
remain experimental. Their meaning across other topologies is open.

The kernel checks the current activation and local state before
validation, connection and requestDisplay. It holds no USB4 domain
lock during these calls. A failure before requestDisplay releases the
new mux. Once the firmware may have seen the request, the owner must
withdraw and wait for scanout to stop before releasing the mux. HPD
remains a separate operation after receiver checks.

Local tests exercised the following paths.

* An arm64 guest ran the driver graph helpers over 36 synthetic
  paths. Three produced the expected targets. The other 33 failed,
  including missing, malformed and out-of-range port information,
  invalid endpoints, mismatched crossbars and an unsupported input.
* A host harness with address and undefined behavior sanitizers
  exercised unplug during each firmware call, replacement during
  domain acquisition, concurrent removal and failed withdrawal.
  Each of 801 successful selections had one matching deselect.
* Object builds covered built-in, modular and absent providers,
  including the display branch without the companion host interface.
  Unreachable combinations had no references to the optional APIs.

Hardware validation is pending. Compare the same call boundaries as
build 44 and check that validation and connection each occur once
between mux selection and the display request. Retain the independent
checks for receiver readiness, first mode, native EDID, visible RGB10
and PQ output, and both stages of removal. Timing on one route cannot
establish a general performance improvement.

### For Humans — direct hardware result on build 45

The scoped start succeeded on the first activation. The source and
transmitter owner matched. Only the kernel held the crossbar. One
validation and one connection followed selection, with the display
request next and HPD sent separately after readiness checks.

| Function entry from the start of preparation (ms) | Build 44 | Build 45 |
| --- | ---: | ---: |
| Host preparation | 0.002 | 0.002 |
| Crossbar lookup | 2.361 | 1.284 |
| Mux try-select | 2.392 | 1.294 |
| Request helper | untraced | 1.318 |
| Validate target | untraced | 1.319 |
| Connect target | untraced | 1.938 |
| Request display | 34.261 | 2.520 |
| HPD assertion | 77.274 | 84.834 |
| AV service init | 598.664 | 606.340 |
| First property transfer | 2184.805 | 2190.838 |
| First atomic modeset | 2324.929 | 2324.863 |

The interval from mux selection to request fell from 31.869 to
1.226 ms. Most of the intervening checks still ran in the test
harness after the reply. The gap from reply to the HPD write grew
from 39.328 to 78.748 ms. The timing of the first modeset was
effectively unchanged. These are individual trials. Trace setup
and preflight precede the time origin.

The first mode was uncompressed 5120×2160 at 71.998 Hz in RGB10
SDR. A single temporary desktop color change selected BT.2100 PQ
at the same timing. KMS reported type 1 metadata. The camera
distinguished both patterns in each mode. The native EDID had
three valid blocks. USB4 ran two 20 Gb/s lanes each way and the
negotiated display link was HBR3 ×4. No FIFO, AER or DART error
was observed. Peak luminance and brief display defects remain
outside this check.

Upon unplug the loss worker entered 3 microseconds before the
single HPD withdrawal call, which preceded normal cleanup by
521.119 ms. The first atomic disable followed DCP hotplug work by
3456.704 ms. The matching release deselected the mux once,
83.883 ms after disable began. The owner cleared and all nine
observed power domains suspended.

### For Humans — raising HPD from the same activation

The display side can now submit preparation, the display request,
a receiver check and HPD as a single operation. The older scoped
start and standalone HPD commands are rejected. A separate claim
still excludes native output users and preserves the scanout
retirement checks at release.

After requestDisplay returns, the connection manager rechecks the
same loss subscription, the path and both adapters. The display
driver rechecks its own state and the source again after the
domain lock drops. A pending unplug can still race an in-flight
firmware call. Both the loss worker and explicit cleanup use the
same recorded withdrawal result.

A local harness exercised unplug during each firmware call,
replacement while waiting for the domain, and loss immediately
after final validation. A missing, failed or stale check withheld
HPD. Failed withdrawal retained ownership without a retry. All
808 successful simulated mux selections had one matching release.
Object tests covered the optional providers as built-ins, modules
and absent, including builds without the companion host interface.

Hardware validation is pending. Check that the entire sequence,
including the HPD entry, fits inside one activation. Compare the
time to HPD separately from the intervals to the AV announcement,
first display properties and first modeset. On build 45 the AV
announcement preceded the first properties by about 1.58 seconds.
The cause of that interval is still open.

### For Humans — direct hardware result on build 46

One activation took 7.93 ms. All eleven traced entries, from host
preparation through receiver validation and HPD, occurred in order
within that call. The source, display claim and kernel mux owner
matched. HPD was asserted once.

| Time from preparation entry (ms) | Build 45 | Build 46 |
| --- | ---: | ---: |
| Mux try-select | 1.294 | 1.029 |
| Request display | 2.520 | 2.247 |
| Revalidate in connection manager | separate checks | 5.660 |
| HPD assertion | 84.834 | 7.054 |
| AV service init | 606.340 | 528.282 |
| First property transfer | 2190.838 | 2116.619 |
| First atomic modeset | 2324.863 | 2238.813 |

These single trials measure the activation path. On build 46 the
instrumentation took 1.872 seconds to set up before preparation.
There were 35 short receiver read timeouts before HPD and six after
it. The manager reported completion 504 ms after HPD. The AV service
appeared at 521 ms. Another 1456 ms elapsed before the first group 0
command 21. Moving the HPD check into the kernel removed most of the
request-to-HPD gap. The two longer downstream intervals remain.

The first selection was uncompressed RGB10 SDR at 5120×2160
and 71.998 Hz. A temporary change to BT.2100 PQ with type 1
metadata preserved that timing. The camera distinguished both
patterns in each mode. The native EDID had three valid blocks.
The link used HBR3 ×4 over two 20 Gb/s USB4 lanes each way.
No FIFO, AER or DART errors were observed. The pattern test
does not measure peak brightness or exclude brief artifacts.

On removal the loss worker called HPD low once, 3 microseconds
after entry and 520.503 ms before explicit cleanup. DCP hotplug
work preceded atomic disable by 2979.250 ms. The matching final
release deselected the mux once, 59.060 ms after disable began.
All claims cleared and all nine observed power domains suspended.

### For Humans — releasing the route after scanout stops

On build 46 the desktop kept the disconnected output enabled for
nearly three seconds. Userspace waited for disable and asked the
driver to release the mux. The new driver can finish a physical
unplug itself. It needs three things to be true at the same time.

* The source was lost and the withdrawal succeeded.
* The display controller reported the connector disconnected.
* The CRTC is inactive and disabled, with hardware programming
  complete for the current state.

Each event gives the release worker a chance to check the claim.
The worker takes a snapshot of the owner under the HPD mutex.
It then drops that mutex and checks again under the CRTC,
lifecycle and HPD locks in that order. This allows the display
server to finish a modeset and protects a replacement claim.
A failed withdrawal or mux deselection retains the owner.

The scoped HPD path now follows the validated source and claim.
The older lab path still uses its original platform checks.
A native disconnect must leave a claimed transmitter alone.
The host also supplies the prepared rate per lane and lane count.
The display driver uses those limits for capability queries and
rejects settings above them. Mode checks still use the settings
actually accepted. The host currently prepares HBR2 or HBR3 on
four lanes. This does not establish hardware coverage of HBR2.

A local harness exercised 192 event schedules, 128 replacements
while a release was blocked and 256 unplug and unbind races.
All 1,321 simulated mux selections had one matching release.
The callback tests used 12 synthetic rate and lane combinations.
Six release tests also passed in an arm64 guest with real DRM
locks, workqueues and completions. Hardware calls were simulated.

The next direct trial still requires a userspace claim and one
activation. Install the trace filters before powering the monitor.
Time source publication, preparation, HPD and the first modeset
separately. On removal, check for one withdrawal, a notification
after hardware completion, one kernel mux deselection and no
userspace transmitter command. Hardware results are pending.

### For Humans — direct hardware result on build 47

The kernel released the display route on unplug with no userspace
transmitter command. The loss worker entered the only HPD withdrawal
call 4 microseconds after it started. The call succeeded. Two early
release checks left the route with the existing owner. The desktop
began disabling the CRTC 3434.524 ms after DCP hotplug work.

The trace then showed the hardware completion helper, the notification
from the atomic commit tail and a final release worker. That worker
rechecked the claim and deselected the mux once, 12.573 ms after
disable began. The owner cleared, the connector was disabled with
an empty EDID cache and all nine observed power domains suspended.
This was one physical removal of a direct display.

The startup trace was ready before monitor power. Times below use
function entries on the same monotonic clock. Source start means
the connection manager called its new source hook. Cable detection,
router discovery and the initial path setup precede this point.

| Event | Time from source start (ms) |
| --- | ---: |
| Scoped preparation | 853.896 |
| HPD assertion | 859.715 |
| Receiver completion callback | 1363.322 |
| AV service initialization | 1381.319 |
| First atomic modeset | 3101.025 |

Userspace still inspected the route, claimed the transmitter and
requested one activation. All eleven entries through HPD fit in that
call. The interval from preparation to HPD was 5.819 ms. Starting
directly from the source event could reduce the preceding delay.
The first modeset still took 2247.129 ms from preparation.

The native three-block EDID passed validation. The host and receiver
used HBR3 on four lanes, with two 20 Gb/s USB4 lanes each way. Four
maximum-rate replies agreed with the accepted rate. The initial mode
was uncompressed 5120×2160 at 71.998 Hz in RGB10 SDR. One temporary
color change selected BT.2100 PQ at the same timing. KMS reported
type 1 metadata with zero mastering and content light levels.
The camera resolved both patterns in both modes. No FIFO, AER or
DART error was observed. This test cannot rule out brief visual
defects, establish brightness or validate a different receiver.

### For Humans — starting the stream from the USB4 notification

On build 47 preparation began 853.896 ms after the host published
the source. The next lab build removes the userspace claim and
activation from that interval. The driver reuses the existing
activation and loss paths. Automatic startup is opt-in. The new
code makes no decisions based on display identity or timing.

At DRM registration the driver looks for a single eligible fixed
transmitter and checks the native connector graph and shared
crossbar. An offer for a new input schedules an idle claim and
one activation. Shutdown drains callbacks before unbinding the
CRTCs. A failed activation can still require withdrawal. Failed
withdrawal retains the route. A busy transmitter, including one
still draining, declines a new offer. There is no pending retry
when the old scanout later completes. Already-active tunnels
and automatic startup after an early offer are separate work.

A virtual arm64 guest ran the connection manager with the extracted
display path, real workqueues, DRM locks and simulated firmware,
GPIO and mux operations. It passed 64 consecutive attach and loss
cycles, removal during a blocked display request, firmware errors,
a native HDMI conflict and failed pre-HPD validation. A separate
sanitizer harness passed 256 simulated HBR2 and HBR3 cycles, 128
interruptions across startup and 21 failure cases. These results
establish software ordering under the tested conditions. Physical
speedup, a lower-rate sink and the intermittent artifacts on the
other receiver remain unverified.

The bench observer will require one offer through HPD with zero
userspace transmitter commands, native EDID before first modeset
and matching ownership until removal. Compare source to preparation
separately from HPD to first modeset. The latter includes firmware,
the AV service and desktop scheduling. A shorter first interval
alone cannot establish a faster visible picture.

### For Humans — reconnecting before the old CRTC is disabled

This topic starts at the build 48 source and contains an offline
follow-up. The staged build 48 does not contain this change.

The build 47 measurement left a 3.4 second interval between
hotplug and atomic disable. Test the order of events without
depending on any particular interval. In an arm64 guest, connect
a second source at each of these boundaries and keep it present.

| Arrival relative to the old output | Prior worker | Shared worker |
|---|---|---|
| After withdrawal, connector still marked connected | Missed | Waits |
| After disconnect, CRTC still enabled | Missed | Waits |
| After disable, hardware completion pending | Missed | Waits |
| Hardware done, final release notification pending | Missed | Can release and start |
| Old route released | Starts | Starts |

The first four cases left 64 of 64 replacements unprepared on the
prior implementation. All 16 controls after release succeeded.
The shared worker prepared each replacement exactly once across
all 80 cases. A separate case held the loss callback until after
an offer and hardware completion. The old mux stayed selected
until the callback finished the withdrawal.

An intermediate patch tried to start a saved ID from release while
new offers could still claim the transmitter directly. Pausing just
after that claim, disconnecting the saved input and attaching a
third one lost the third offer. The shared worker passed this
ordering. The last input started after the stale claim cleared.

The local guest used the connection manager, extracted transmitter
code, real kernel workqueues and DRM locks with simulated firmware,
GPIO and mux operations. All 16 combined cases passed under KASAN
and lockdep, including cancellation, busy HDMI, failed withdrawal,
failed deselection and unbind. An independent sanitizer harness
checked 512 reconnect sequences including both rate directions and
a replacement disappearing before disable. The full Apple display
driver compiled, as did 19 object configurations.

The prototype retains only the newest pending offer on one shared
transmitter. It does not implement arbitration between simultaneous
displays. It has no test result from a physical fast reconnect.

### For Humans — one receiver read per work item on the direct display

Build 49 combined the shared display worker, DP adapter loss reporting
and the new receiver polling policy. Build 48 already started the
display from the USB4 offer. Each build had one observed direct
attachment. The policy was enabled for publication of one new input.
The driver claimed the transmitter, prepared the source, selected the
mux and asserted HPD without a userspace transmitter command.

The first five rows measure function entries from the connection
manager's source notification on a monotonic clock. The final two
rows isolate shorter intervals. Times are in milliseconds.

| Interval | Build 48 | Build 49 |
| --- | ---: | ---: |
| Source to preparation | 0.053 | 0.061 |
| Source to HPD assertion | 26.462 | 6.215 |
| Source to receiver completion callback | 534.894 | 527.619 |
| Source to AV service initialization | 547.390 | 526.686 |
| Source to first atomic modeset | 2267.935 | 2218.500 |
| CM validation to host validation | 20.542 | 0.001 |
| HPD assertion to AV service initialization | 520.928 | 520.471 |

Each of the 21 receiver work items entered the receiver wait helper
once and made one configuration read. The intervals between read
entries ranged from 25.172 to 27.009 ms. Three later bandwidth
queries are excluded. The observer traced calls already made by
the driver. Build 48 had eight work items and no per-read trace.

AV initialization began 0.868 ms before the last worker read on
build 49. The callback timestamp therefore measures host observation
of completion. It cannot identify the instant the receiver became
ready. AV initialization to command 21 still took 1447.884 ms.
The first modeset was 49.435 ms earlier in this pair of runs.
One attachment per build cannot establish a typical latency gain
or the time to the first visible frame.

The native three-block EDID passed validation. Four maximum-rate
replies matched HBR3 on four lanes. USB4 carried two 20 Gb/s lanes
in each direction. The first mode was uncompressed RGB10 SDR at
5120×2160 and 71.998 Hz. One temporary BT.2100 PQ request preserved
the timing and HPD. KMS reported type 1 metadata with zero mastering
and content light values. The camera distinguished both patterns in
both modes. The saved desktop configuration was unchanged.

On removal the driver entered HPD withdrawal once, 4 microseconds
after entry to the loss worker. Hotplug work preceded atomic disable
by 3482.223 ms. The driver released the mux once after hardware
completion, 5.121 ms from disable entry. All claims cleared and all
nine observed domains suspended. No FIFO, AER or DART errors appeared.

The PHY pipe handler warning, early firmware transport timeouts,
PCIe link down with an unauthorized peer and the DCP clock mismatch
also appeared on build 48. Their impact remains undetermined.
Physical overlap, a display unplugged behind a powered dock, lower
rates, resume and artifacts on the other receiver remain open.

### For Humans — display ownership at the suspend boundary

A new input can arrive while workqueues are running but the display
driver is still blocking new requests for sleep. A claim can also
outlive its offer if the sleep gate closes before preparation.
For a path that disappears without a loss callback the old watch
can block a replacement on wake.

The display driver now retains an unprepared ID across the gate
and associates any deferred release with its claim. The saved atomic
state excludes a watched output whose source has gone away. After
the gate opens, registered outputs queue the normal loss or release
work as needed. A failed withdrawal still blocks route reuse. The
power notifier sends no firmware requests.

An isolated arm64 guest reproduced eight failures in nine initial
orderings. The unchanged-source control passed before the change.
The final combined run passed 111 tests with KASAN and lockdep.
It used the display workers and USB4 source code with simulated
hardware, firmware calls and sleep transitions. Cases included
32 replacements while paused after claim, eight preparation failures
at the release boundary and unbind before activation.

Four tests exercised the DRM resume filter with three saved outputs,
checking modes, planes, connector assignments and reference counts.
The previous filter failed both cases with a retired source. The new
filter passed all four and preserved the other healthy outputs.

On this Apple host an active link normally survives suspend-to-idle.
Its NHI pauses the control channel and retains the tunnels. Look for
the same source and claim on wake, with no second preparation or mux
selection. A new offer after actual loss requires the host policy
to be enabled at publication. A retained-link wake cannot validate
replacement after teardown. Neither case has been tested on hardware
with this change yet.

### For Humans — direct attachment with the suspend changes, build 50

The display driver was registered before the host offered a source.
One opt-in offer reached HPD in the expected 21 steps. The trace
contained no userspace transmitter stores. The policy returned to
off after publication. All 2238 connection manager records were
captured. There was no second offer or HPD assertion.

| From source publication, ms | Build 49 | Build 50 |
| --- | ---: | ---: |
| Preparation | 0.061 | 0.058 |
| HPD call | 6.215 | 6.553 |
| Receiver completion callback | 527.619 | 522.436 |
| AV service initializer | 526.686 | 528.125 |
| First atomic modeset | 2218.500 | 2225.512 |

Each column represents one attachment. In this run the receiver
worker made 21 single reads, 25.990 to 26.990 ms apart. The first
host validation entry followed the connection manager entry by
one microsecond. Receiver completion and AV initialization switched
order between runs. These are software timestamps.

The first command 21 arrived 1448.212 ms after AV initialization.
The last selected service entry before the gap was an auxiliary
service callback at 3.735 ms. The next compact call handler entered
at 1448.097 ms. The selection spans all display controllers. Gaps
in this trace cannot establish downstream AUX or firmware activity.
The video-open worker entered 122.937 ms after the command 21 log
and called the service four microseconds later. Dispatch of that
worker cannot explain the earlier pause.

USB4 negotiated two 20 Gb/s lanes in each direction. Four source
replies matched HBR3 on four lanes. The three-block native EDID
passed checksum and capability checks. The first mode was uncompressed
RGB10 SDR at 5120×2160 and 71.998 Hz. A single temporary BT.2100 PQ
request preserved timing and selected type 1 metadata. Mastering
and content light values were zero. The camera distinguished both
patterns in each mode and its settings were restored. The saved
desktop layout did not change. This checks video and host HDR state,
without measuring the optical transfer function.

As before, the pipe handler warning and four transport timeouts
preceded source publication. Both modes produced a display clock
warning. No FIFO, AER or DART error was observed. This attachment
checks the normal startup path. It does not exercise late registration,
a competing path, receiver replacement or system sleep.

### For Humans — idle engines and sharing a transmitter with HDMI

These are software tests after build 50. The hardware run kept the
external display engine awake and the physical HDMI port empty.
The guest uses the driver workers, modeset locks and simulated GPIO,
firmware, crossbar and power operations. It can test ownership and
call order. It cannot verify electrical behavior or firmware restart.

With an idle external engine the original guest lost an offer before
preparing the input. The updated worker restarted the engine once,
prepared the input once and raised HPD once. A non-consuming check
in the USB4 driver rejects a withdrawn offer before wake. Preparation
still checks the activation after wake. The tests included 19 busy
or unsupported cases, four restart errors, system sleep and seven
changes during restart. A separate check of the idle worker covered
2688 combinations of state and return value. It suppressed 16 retries
while the tunnel owned the transmitter and left the other decisions
unchanged. A successful release now requests the next idle check.

There were two ways to strand the transmitter when a native HDMI
sink appeared. A high GPIO before path loss blocked HPD withdrawal.
A high GPIO during the display request blocked release of the request
before HPD. Both left the mux selected after scanout stopped. Each
case now performs one matching cleanup and releases the mux once.
An HDMI signal still prevents starting a new tunnel.

The driver remembers a debounced HDMI level during USB4 ownership,
including while scanout drains. It checks the level again after the
old owner releases the hardware. The guest observed no native
connection while USB4 was live or its commit unfinished, then one
connection on successful release. Removal before release, a failed
GPIO read, failed withdrawal and failed mux deselection did not
start the native output. The guest also exercised replacement and
a retained or lost source across the software sleep boundary.

The final KASAN and lockdep guest passed 137 tests, including 13
native handoff cases. The private ARM64 configuration linked and
20 combinations of USB4, crossbar, driver and header availability
compiled with the expected symbol dependencies. The public USB4
built-in guest passed 55 Thunderbolt and four crossbar tests. The
modular build passed too. The USB4 source check is in 3a4a8776c2.

The tests cover one shared transmitter. They do not establish
simultaneous operation on that engine or the reverse handoff when
a new USB4 offer arrives while native HDMI is already using it.

### For Humans — USB4 arriving during native scanout

The reverse order originally lost the USB4 offer while HDMI was
active. The guest observed no preparation after native disable even
though the same input was still available. Keep only an unprepared
activation ID while the native port, connector or CRTC is busy. A
newer offer supersedes it. The connection manager still decides
whether the input can start. This does not extend its deadline.

In the simulated driver, all six orders of port release, disconnect
notification and final commit led to exactly one preparation and HPD
assertion after all three completed. A sequence of 15 offers used only
the last one. Removing an input, completing or stopping the tunnel,
ending receiver discovery or disabling a path prevented preparation.
One failed validation followed by 12 idle and resume notifications
did not run preparation twice.

The native disconnect now preserves errors from mux and PHY shutdown.
The guest refused a new tunnel after each of those failures and after
a failed display release. A failed deselection did not unlock the mux
twice. Native hardware operations were simulated. The combined ARM64
guest passed 145 tests with KASAN and lockdep. These cases still need
hardware coverage, including the receiver timeout on a busy host.

### For Humans — Color choice after link training

The DCP table can arrive before the final rate and lane count. The
old short list kept favored formats and a lowest-cost fallback, but
could miss a higher ranked color that fit between them. For example,
on a simulated 849.25 MHz timing at HBR2 on four lanes, 10-bit 4:2:2
fits and 8-bit RGB does not. With both 8-bit and higher scored 10-bit
4:2:2 available, the old selector used 8 bits. The new one uses 10.
This example adds a synthetic option. Neither recorded table offered
that option for the tested timing.

Keep the preferred SDR color at each of the five supported stream
costs. For a given timing, link and bit cost, every candidate faces
the same uncompressed bandwidth check. The parser preserves firmware
order for equal scores within a priority group. HDR still requires
a separate RGB10 PQ choice for the timing and sink. The selector
does not enable DSC or 4:2:0.

Two recorded tables with 12 timings each gave unchanged results for
all 576 SDR and HDR decisions across four rates and three lane counts.
An independent full search agreed on 196,560 decisions from 8,192
synthetic tables, including all subsets of the 12 format and depth
pairs. Among the SDR decisions the new selector found 8,691 higher
ranked colors and resolved 135 ties differently. All HDR decisions
and native default choices were unchanged. These are policy rankings,
not measurements of picture quality.

The ARM64 guest passed the three apple-dcp-color KUnit cases together
with 54 Thunderbolt and four crossbar tests under KASAN and lockdep.
An offline harness also exercised the format budget through 2,016
paired rate and lane requests across 36 adapter pairings. This does
not establish receiver behavior on a real reduced link.

### For Humans — identifying the display after a route change

The DCP can reuse a transmitter and the same AV service across
different displays. A delayed DisplayAttributes transfer could
restore HDR support from the old display even though the timing
table had already been retired. Physical dimensions and HDR
support now follow the same connection generation as the table.
A successful current transfer can arrive before or after the
timings. A failed current transfer clears the attributes and
keeps the panel fallback.

The DRM EDID property is now the only cached EDID. Its generation
changes on a service rebind, a change of tunnel owner, display
loss or a controller crash. Recheck the generation after reading
the service, before publishing a reply. A missing EDID leaves
the firmware modes available and discards the previous identity.
The old lab-only metadata override fallback has been removed.
When the EDID omits dimensions, the firmware dimensions can still
change on a later probe without a second EDID transaction.

An arm64 guest split synthetic property lists across route
changes. Eight of 16 checks failed before the fix. All 16 passed
afterwards. A DRM connector fixture used synthetic AV replies.
Reusing one service used to leave display A in the EDID property
after display B supplied its timings. With the fix, two probes
of A used one read, swapping to B caused a new read, and a failed
read showed no EDID until a successful retry. A simulated HDR to
SDR swap cleared PQ and Type 1 from the DRM display information.
The expanded suite passed 15 cases including 343 combinations of
capability fields. Replays of both saved timing tables preserved
all 576 link and color decisions.

A transfer first observed after the change cannot be attributed
to a prior display from the host generation alone. This is guest
coverage. A physical swap through a powered dock and a same-port
reconnection still need validation.

### For Humans — experimental PQ preset

The opt-in HDR property selects a firmware color mode. A guest
compared two Type 1 PQ requests at the same timing. Changing
mastering and content luminance changed the reference DP packet.
Both requests previously reached the driver boundary with the
same timing, color and bootstrap fields. The current protocol
has no path here for sending arbitrary mastering data.

Allow PQ with zero optional values or the ITU-R BT.2100 Table 2
primaries and D65 white with zero luminance fields. The DRM
coordinates use units of 1/50000. Reject other payloads before
the firmware call. A compositor requesting custom mastering
data must handle a failed atomic check. The driver still requires
a full-range RGB10 PQ choice at the requested timing, BT.2020
RGB, the display attributes, and a link that fits. The EDID
must also advertise PQ and static metadata Type 1. Failure to
read the EDID leaves SDR available.

The simulated connector now rejects an SDR-only replacement
even if a new EDID arrives between atomic check and commit.
Tests cover 128 EDID flag sets, 448 single-bit changes across
two accepted payloads and the descriptor, twelve link choices,
native and tunneled connectors, service loss and retry.
The modeset boundary in this test is a capture stub. A badge
or a color ID cannot verify the actual HDR secondary data
packet. Full metadata support still needs transport evidence
and an independent check on the wire. Keep this lab option off
by default.

### For Humans — independent restore of usable outputs

System resume restores the saved DRM configuration in one commit.
An external output may retain a source while losing the timing,
PQ capability or lane budget. In a two-output arm64 guest those
changes could reject the whole desktop. Dropping a lost route
also left the old encoder selected after the CRTC reset. The DRM
helper warned when it tried to detach that encoder.

Check the saved state under the existing resume locks, after
DRM reset. Remove unusable outputs with their planes, encoder,
HDR blob, colorspace and VRR settings. A temporary disconnected
flag alone does not invalidate an otherwise usable retained
mode. Only the suspended state gets this special handling.
Ordinary requests still have to validate as submitted.

The guest fixture went from 7 of 17 to 17 of 17. Adding planes
and dropping a timing during reset found one more failure.
Moving the check into the restore transaction fixed it. The
expanded suite passed 24 cases with the real DRM state helpers
and simulated display operations. It checked re-enabling a
discarded output, repeated framebuffer and PQ preservation,
and keeping the external output when the panel fails.

The in-tree apple-dcp-resume suite covers the retained, reduced
link and lost timing cases. Build with DRM, system sleep, KUnit
and DRM_APPLE_KUNIT_TEST enabled in the kernel. This does not
test physical power transitions, firmware response or an unplug
after validation. A discarded output needs a new valid modeset.

### For Humans — run the public stack in an arm64 guest

The two lab branches carry different parts of the stack. Testing
the display branch alone misses the host's automatic source
listener. To reproduce the combined build, fetch the history
and blobs of both usb4/dp-reconnect-lab and
usb4/cio4-dp-reconnect-lab into one Git repository. From the
display branch on an arm64 Linux build host run

    bash usb4-notes/tools/test-display-stack.sh

This uses the normal kernel build dependencies, Clang, Rust
with its library sources, bindgen, GNU tar, timeout and
qemu-system-aarch64. Tested with Clang 22, Rust 1.100,
bindgen 0.72 and QEMU 10.2. Use JOBS to set parallelism and
TMPDIR to choose a filesystem with room for a kernel tree
and build output. The command prints the new working directory
and leaves it for inspection. It does not install anything.

The script pins both revisions at the top. The host series includes
the USB, ATC, SPMI Type-C and Thunderbolt development branches.
Keep its whole DWC3 driver together because the endpoint
callback changed between bases. Retain standalone DPTX from
the display tree. This is a test composition for the listed
configuration. Do not use the resulting image on a Mac.

The script checks configuration and linked symbols, runs the guest
with KASAN and lockdep, and checks the exact pass counts for all
seven suites. The expected counts are at the end of the script.
The guest uses software emulation without device passthrough.
These tests cover driver decisions and the build interfaces.
There is no real display firmware, physical link or optical
measurement in this test.

### For Humans — a delayed fallback could signal the next frame

DCP signals presentation with a swap completion. Disconnects
and flushes that cannot submit a swap can also schedule a
fallback. In an arm64 guest, the first swap completed while
its fallback was outstanding. After the next flip started,
the old worker signaled the new frame's DMA fence. That lets
the application reuse a buffer before the new swap completes.

Tie the fallback to the pending event under the DRM event lock.
If the next flip also requests a fallback, the first worker
must leave the event for the next pass. Two KUnit tests hold
the first worker across the real driver callbacks. Both fail
on the old code and pass with the change. The larger local
test passed 4 of 17 cases before and all 17 after. It includes
a DMA fence, 128 intervening swaps, two outputs sharing a DRM
device and a missing CRTC. Omitting the check for a requeued
worker broke both replacement cases needing another fallback.

The AFK link change and synthetic vblank waits now sleep on
their workers. They retain the 10 and 5 ms minimums. In an
emulated arm64 kernel with high resolution timers, HZ=1000
and KASAN and lockdep disabled, 40 interleaved samples
per variant gave the following medians for a link change.

| Wait | Scheduled worker time | Elapsed time |
| --- | ---: | ---: |
| Original delay | 10.04 ms | 10.02 ms |
| Sleep with 500 microseconds of slack | 0.12 ms | 10.58 ms |
| Sleep with 100 microseconds of slack | 0.12 ms | 10.25 ms |

Worker runtime and wall time are separate guest measurements.
The scheduling overhead differs with instrumentation. The
sleeping variant with the narrower range yielded in all 40
samples and preserved the requested minimum. This measures
CPU availability in emulation. It does not predict hardware
latency or establish a cause of physical display artifacts.

### For Humans — keep the image until its layers are replaced

An active CRTC can skip a flush when its command channel is busy
or a frame allocation fails. The controller can also reject an
update. DRM still needs to retire the application transaction.
The old framebuffer list associated that retirement with the
last completed swap, including swaps on other layers. A primary
image could therefore lose its retained reference after an
overlay update even though the primary had never been replaced.

The driver now holds the visible framebuffer for each surface.
It stages references to the next images before starting a flush,
then associates them with the controller's swap ID. Only a matching
completion changes scanout, and only for the supplied layers.
A skipped or rejected frame leaves the previous image retained.
Retired references are released in the existing submission context
or after transport teardown. An unsent flush retains at most one
staged set, including after repeated skips.

Nine KUnit tests exercise the actual Linux framebuffer references.
They cover 128 skipped updates, rejected primary frames followed
by overlay updates, late and unmatched completions, partial layer
replacement, a shared framebuffer on four layers, swap ID wraparound,
completion before submission returns, interleaved clear responses
and unbind. The public arm64 guest passed all 80 tests across its
six suites with KASAN and lockdep enabled. The private integration
guest passed 79 and the native configuration linked cleanly.
These results verify software ownership decisions. Physical display
artifacts and wake behavior still require hardware validation.

### For Humans — retained USB4 alone did not restore the display

A single coordinated suspend-to-idle test used the existing
private lab kernel, before the offline framebuffer changes.
The host spent approximately five minutes asleep and resumed
on the same boot. The suspend success count increased once
and the failure count stayed unchanged.

The USB4 source, display claim, mux route and peer topology
were retained. The control channel froze and thawed once.
There were no observed source withdrawals, route releases
or new display requests. USB4 returned at two lanes in each
direction at 20 Gb/s per lane. The observed AER and DART
fault counters remained zero.

The LG nevertheless remained logically disconnected and disabled
after wake. Both CRTCs were disabled before kernel suspend.
Both controllers powered down. The explicit HPD removal message
came from the controller that selected the internal panel mode.
The controller that selected the external mode closed its video
link without a logged unplug. The two generic hotplug function
entries have no argument data. Neither entry ran the connector
hotplug worker. The earlier attribution of a negative hotplug
to the external controller was unsupported.

The driver has a separate path that clears the external connector
during platform suspend. It invalidates the fixed HDMI connector
even when its transmitter belongs to an active USB4 route. This
can strand a retained output if the compositor already disabled
both CRTCs. In that case DRM has no active external mode to replay,
and no new physical plug is required to occur. The resume trace
contains one source check after thaw and no saved-output loss
check. Only the panel selected a mode on wake.

Compare ordinary display disable and enable with a system sleep
between the same two operations. Include a withdrawn source and
a real sink disconnect so that retaining an output cannot hide loss.

### For Humans — a pre-blanked connector can be lost in platform suspend

A two-output arm64 guest isolated the shared connector lifecycle.
Both CRTCs were disabled by DRM before device suspend. The control
disabled and re-enabled the displays without sleep. For the sleep
case the platform callbacks ran between the DRM suspend and resume
helpers. The fixture substituted the IRQ, GPIO, firmware calls,
hotplug notification and USB4 subscription result. It exercised
the driver callbacks and connector detection with real DRM atomic
state. No display hardware was attached to the guest.

The control could enable the external CRTC again. Adding system
sleep on the original driver cleared connector presence even with
the same watched source. Three of the initial 18 cases failed.
With 1597fb04d049 the driver saves the claim of an asserted
watched tunnel and checks it again on resume. All 33 expanded cases
passed, including removal, a replacement claim, an explicit
negative sink callback and arrival of a fixed HDMI input.

The last five cases kept the connector present but removed lanes,
rate, both, sufficient bandwidth or the requested timing. Atomic
enable failed in each case while the panel stayed active. After
restoring the accepted link and timing the same connector could
be enabled. The patch does not infer usable bandwidth from a
live USB4 subscription.

The separate unmodified public build passed all 80 in-tree cases
using the pinned display stack recipe with KASAN and lockdep.
The corresponding private integration guest passed 79. The private
hardware candidate contains only this connector change relative to
the kernel that reproduced the failed wake. Actual display wake
still needs a display-only blank and restore control followed by
a coordinated sleep test. Confirm output state, negotiated rate
and lanes, accepted timing, HDR metadata and visible scanout.

### For Humans — removal with the external CRTC already off

Following the failed physical wake, a separate observation verified
the same USB4 source and route with no cached EDID, no CRTC assignment
and the internal panel active. The disconnected connector still held
PQ metadata and the BT.2100 color property. Neither proves scanout.

Powering down that sink produced the expected DP tunnel and domain
removal events. The source loss worker withdrew the request once
with a successful return. The route release worker deselected the
mux 18.678 ms after entry to the loss worker. No userspace transmitter
store or new display request was observed. All nine associated power
domains suspended. This covers removal from an already idle output.
The earlier display restoration failure remains a separate result.

### For Humans — a retained connector can still block the whole desktop

A fresh direct connection on the private kernel with the retained
claim change went from source start to HPD in 6.26 ms and to the first
atomic modeset in 2.220 s. The first mode was uncompressed 5120 by
2160 at 71.998 Hz, RGB10 SDR over HBR3 with four lanes. A temporary
change to BT.2100 PQ preserved the timing and the camera confirmed
alternating patterns. The EDID came from the connected sink.

A display-only blank turned off both CRTCs. Both came back with the
same EDID and PQ output and the camera confirmed the patterns again.
There was no rate or lane change in this control.

On one suspend to idle the compositor again disabled both outputs
before device suspend. The source checks ran on suspend, resume and
after USB4 thaw. The same claim, route, dual 20 Gb/s lanes in each
direction, connector presence and cached EDID survived. No new
source request, withdrawal or connector invalidation was observed.
Lane and rate setters ran during suspend. Entry tracing alone does
not establish their target, arguments or results.

Neither CRTC came back. The compositor reported the displays on,
but its atomic updates failed with EINVAL. A temporary internal-only
layout at the original refresh left the panel disabled. Changing
the panel refresh forced a full modeset, restoring the panel. Its
original refresh then worked again.

A separate request to add the same external PQ mode while keeping
the working panel fixed isolated the rejection with function return
tracing. dcp_link_fits returned false, dcp_tunnel_color returned
NULL, and dcp_hdr10_atomic_check and drm_atomic_check_only returned
-EINVAL. This localizes the failure to bandwidth validation on that
request. It does not distinguish a missing rate, missing lanes or a
smaller negotiated budget. The panel remained active and the
temporary desktop returned to panel only.

Check how the accepted link changes across device suspend before
advertising the mode on wake. Keep the atomic bandwidth check and
test a single joint enable as well as a panel already scanning out.
A stale external mode can prevent a perfectly usable panel from
being enabled in the same transaction.

### For Humans — delayed link power-down without system sleep

Two more direct attachments used the same kernel and boot, after
separate automatic removals of the inactive output. The laptop panel
stayed on. Each attachment had a new claim and a new USB4 source.

On the first, the transmitter accepted HBR3 on four lanes and the
desktop kept the panel-only layout. The automatic activation check
failed. A later temporary extended configuration failed the atomic
bandwidth check. The lower-bandwidth 30 Hz SDR control also failed.
All five color candidates saw zero rate and zero lanes. That capture
had a gap between the setup and the subsequent requests.

The next attachment again negotiated HBR3 on four lanes. This time a
temporary request as soon as the compositor detected the inactive sink
produced uncompressed 5120 by 2160 at 71.998 Hz, RGB10 PQ. The camera
confirmed both patterns. The transmitter setup was automatic. Selecting
the desktop layout required a separate request.

Disabling just this output reproduced the failure with continuous
observation. About 10 seconds after the controller closed its video
link it issued a link configuration change. The lane count and rate
were both set to zero and both calls succeeded. The next request for
the original mode failed the capacity check before display power-on.
The panel stayed active, the EDID stayed present and the same source
owned the USB4 tunnel throughout. There was no system suspend, new
hotplug request or cable change during this interval.

The short blank completed before this transition. A longer blank is
therefore a useful independent test of the restore path. The observed
delay is specific to the run. A driver should use explicit link state.
Do not infer a timeout from this sample.

### For Humans — restoring a powered-down transmitter

The last display-only failure was followed by a monitored power
removal of the inactive sink. The existing driver ran the withdrawal
and deselected the mux 19.913 ms after the source loss callback.
The internal panel stayed active.

The virtual two-output fixture replayed the observed configuration
change through the DPTX service callbacks. Before 41059d8d3ee2, the
resume check dropped the external output and a separate joint enable
failed with EINVAL. In the latter case both outputs stayed disabled.
These are two independent ways to test the impact of a zero link.

The change keeps an accepted pair as a budget for the next modeset
when a connected, idle transmitter explicitly turns off its lanes and
clock. Atomic check leaves the live link at zero. Successful programming
requires the selected timing and color to fit the live link reported by
the transmitter. The in-tree guest at 8878dea0cb4f passed all 91 cases
including 14 in the resume suite. Cases include active-stream loss,
partial and unannounced changes, HPD low, a different service, a reduced
route limit and deactivation.

A separate local guest replaced the firmware power and mode calls
and counted connector notifications. It exercised 12 more cases with
the real CRTC enable path. A link established during power-on or during
programming succeeded. A missing or insufficient link, lost timing or
firmware error produced a bad link status and a connector notification.
The panel remained active. The guest cannot establish when a physical
transmitter will report its new settings.

Next, repeat the external-only interruption until the transmitter
has explicitly accepted both zeros. Check that the same source and
EDID persist, that the original mode is selected, and that fresh
transmitter replies and visible scanout follow. System sleep remains
a separate test. The physical results above predate this change.

### For Humans — keeping the panel usable during restore

A comparison with an older integration tree separated two failures.
That tree had the idle-link change but still checked for a lost
tunnel before DRM reset the CRTCs. It passed both idle-link cases.
In all eleven cases with an invalid external mode the combined
restore returned EINVAL. Both CRTCs stayed inactive.

Using the saved-state check from 9d19c9c41b after reset preserved the
panel in those eleven cases. All fourteen cases passed in the same
arm64 guest. This check applies to the duplicated suspend state. It
does not permit a normal desktop transaction to succeed partially.

Supplemental guest tests used a 5120 by 2160 timing at 849.25 MHz,
a four-lane HBR3 path and a saved RGB10 PQ request. The in-tree
cases and ten HDR scenarios passed on each branch with its own
color selector. A DRM blob stood in for cached EDID presence. The
tests covered the state transitions without parsing EDID or
sampling a physical sink.

The combined integration fixture passed 36 cases, including those
24 and the 12 controller simulations. For a supported saved HDR
mode it checked that the selected color ID reached the programming
path and that the accepted live rate and lane count came back.
For an unavailable external mode it checked that the external
encoder, HDR metadata and colorspace were cleared while the panel
remained active. Physical display-off recovery and system sleep
still require separate checks.

### For Humans — a new desktop transaction after both CRTCs went off

A compositor may detach both CRTCs before device suspend. The
kernel then saves and restores an inactive pair. Only a later
desktop request enables the displays. The saved-state correction
cannot make that ordinary request succeed partially.

Two KUnit cases now exercise this order. Both begin with a panel
and an external display, turn both off and shut down the idle
transmitter during the DRM sleep interval. The first enables both
outputs with a fresh atomic commit. The second reduces the route to
one RBR lane. The joint request fails with EINVAL and neither CRTC
changes. A separate request for the panel succeeds.

The combined arm64 guest passed all 93 tests in six suites with
KASAN and lockdep. The display fixture checks DRM state without
programming a physical screen.

A separate simulated-controller fixture added twelve cases to the
36 above. Both implementations passed all 48. The extra cases
started from an active 849.25 MHz RGB10 PQ stream. Five recovered
with sufficient bandwidth, including transmitter shutdown before,
during and after the DRM suspend interval. Five invalid requests
failed validation and allowed a separate panel commit. In two
cases the controller failed to establish enough bandwidth during
programming. Each signalled a bad link once and left the panel on.

Removing just the idle budget lookup from the integration fixture
left the five rejected cases unchanged. The other seven failed
validation before power-on and left both outputs off. This isolates
the effect of that lookup in the guest. The original physical wake
trace does not identify the values accepted by the transmitter.

### For Humans — applying the route limits to an active link

During validation, the driver checked the limits on a saved idle
link but used a trained link directly. Two tests keep a trained
two-lane HBR2 pair and deliberately change another input to the
restore check. A reduced RBR limit leaves too little bandwidth for
1080p60 RGB8. A different transmitter owner makes the old pair
irrelevant. The old check retained the external CRTC in both cases.

The same owner and rate and lane checks now apply to both pairs.
The two tests restore only the panel. A third test trains at HBR
within the original limit. Both outputs resume because that rate
is sufficient. The combined guest at f3158aee6d8a passed all 96
cases, including 19 resume cases.

A separate controller simulation injected an inconsistent owner,
lane limit or rate limit at the return from programming. Each case
now reports a bad link once and keeps the panel active. All 48
previous scenarios and two unclaimed-port controls also passed.
The unclaimed path accepts a live link and cannot borrow a saved
idle budget even if both service pointers are empty.

These are artificial inputs. The normal route transition clears
the link and serializes ownership changes against programming.
The tests enforce consistency at the point of use. They do not
establish that a live route changed during the physical wake.

### For Humans — a power change with the mode still assigned

A desktop can clear ACTIVE while keeping MODE_ID and the connector
assignment. The DRM contract in drivers/gpu/drm/drm_crtc.c lets it
switch ACTIVE back on without a new resource allocation. This differs
from the earlier tests which fully detached both connectors.

With the modes still assigned, an unannounced loss of the transmitter
rate and lanes left no idle budget. A joint request to turn both
outputs back on failed validation before the driver could power up
either one. The driver now lets a power change on the same tunnel
mode proceed to enable. It still checks the actual timing, color
and link before programming. Other configurations need the normal
atomic checks, including a change of HDR metadata or MODE_ID.

The two new KUnit cases cover a power-only request and a change
from 148500 to 148499 kHz. Both clocks have a 6734 ps period after
rounding. Removing just the mode blob comparison caused the second
case to accept the new mode without a link. The clean combined guest
at 0c7ffff87a1c passed 98 tests including 21 in the resume suite.

A separate mock controller exercised 11 power sequences. Seven had
failed before the change. Six now program the external display and
five signal a bad external link once. All preserve an active panel
in DRM state. The latter group includes missing or insufficient
training, lost PQ support and a lost timing. A successful power
transaction alone does not demonstrate working video.

The original hardware run had no assignment on either connector
after the failed wake. The short display-only blank also removed
both assignments. A new request after a full detach still needs
a valid bandwidth budget. The power-only change is independent.

### For Humans — distinguishing system wake from scanout recovery

The same boot recorded one successful suspend and no failed suspend.
The cached wake interrupt matched the receive interrupt on the
built-in input controller shared by the keyboard and touchpad.
The interrupt alone cannot distinguish an input action.

The first compositor report of EINVAL from an atomic display commit
was logged 105 ms after the kernel reported leaving suspend. The
application journal contains 3,319 failed page flip messages before
the temporary 60 Hz panel request. These are messages, not a count
of distinct commits. Over a thousand were logged after a panel-only
request at the unchanged refresh. Both connectors were unassigned
in a cached DRM sample during that interval.

The first panel modeset was logged about 133 seconds after suspend
exit, directly after the request for a different refresh. The
original 120 Hz panel mode was selected again about 17 seconds later.
No matching failures were logged from panel power-on until the
separate attempt to restore the external display. These timestamps
measure the intervention in this run. They are not a driver timeout
or a measurement of optical latency.

### For Humans — integrating the floating Type-C allocator

The display branch now includes Gravity bits/200-dcp through
d6ebd54fbec7. Merge d93266afe1fe keeps the fixed HDMI suspend
change for a physical sink and retains the AV service for a
tunnel using that engine. Native Type-C work and pending USB4
offers resume under the same lifecycle lock.

A comparison using in-memory substitutes for the crossbar and
runtime power operations covered 77,792 calls. The native output
matched Gravity. The USB4 outputs retained their separate gate.
When a physical output was already selected, setting up a tunnel
left its gate enabled. This checks the software sequence only.
It does not demonstrate concurrent scanout.

The new allocator and DPTX callback disagreed on a two-lane
assignment. A four-lane request signalled completion on a floating
port. The same request failed on a fixed port. Both now enforce
the assignment, and a USB4 route retains its own limit.

Where a port declares a display limit, a shared HDMI engine can
be in use even with physical HPD low. Account for a USB4 claim
through final release. Check the same limit when admitting a
tunnel after a floating route. Leave an automatic offer pending
while full and retry after a release or removal of the constraint.

The combined arm64 guest at b71dac1510c7 with host eb41f98ad7ae
runs 100 KUnit cases in seven suites. Two new cases exercise lane
requests and shared output accounting. Seven additional local
guest cases used simulated ports, a software HPD value and work
receipts to check both claim orders and teardown. Those extra
fixtures are outside the standard test command.

Gravity's device trees at e8d0a02f0a38 have fixed paths on T6041.
T6050 describes three floating engines and one shared engine.
Neither tree specifies a display count limit. The limit tests use
a synthetic topology. This integration does not add a T6050 USB4
source listener or establish a cause for the physical wake issue.

### For Humans — a USB4 offer during the HDMI sampling delay

The threaded HDMI handler checks a rising signal again after 500 ms.
A USB4 offer during that delay used to observe the initial high level
and get dropped. If the signal fell before the second sample, there
could be no native modeset to disable and no later offer.

Keep the newest unprepared offer on an awake engine during this
interval. The existing worker checks native ownership, the GPIO
and source lifetime again when the handler finishes. A positive
level outside this interval keeps the previous behavior. The
receiver deadline is unchanged. There is no additional sleep.

A trial that deferred every positive GPIO reading passed the new
short-pulse test but failed four older cases involving native use,
resume and powered-down engines. It was discarded.

The combined display fixture used the driver handler with a callback
in place of the delay. The old code passed 88 cases and failed the
six new cases on the missing pending offer. With the narrower change
in d5ee37e2ba5c all 94 passed. Only the newest of four offers started
after a transient high signal. An offer pending at simulated suspend
could start once after resume. Removal, ended receiver discovery,
a failed second read and a persistent native connection produced
no USB4 preparation.

A separate arm64 guest used the normal delay and a software GPIO chip.
The original worker missed the offer. The updated worker retried once
after a low sample and left a failed read alone. This guest stops at
a simulated claim without a crossbar. Its eight additional cases and
the combined fixture above are local diagnostic tests. They do not
measure physical signal quality or explain the earlier two-screen
wake with no native HDMI connection.

### For Humans — Type-C work dispatch

A hardware boot logged the deprecated queue notice from
dcp_typec_hpd_work. On this base system_dfl_wq and system_unbound_wq
both use WQ_UNBOUND and WQ_MAX_ACTIVE. Only the latter sets the
deprecation flag. Commit 12f67ea543ec switches native HPD, Type-C
assignment and retirement work to the default unbound queue. The
freezable USB4 workers keep their existing queue.

A ninth local case delivered work to a fixed port and a floating
port. Both ran once before and after the change. The deprecation
notice was present only before the change. These local tests use
substitute callbacks and the Type-C driver's normal dispatch path.

The standard guest now enables GPIO and debugfs. It checks all
100 in-tree tests at 12f67ea543ec with host eb41f98ad7ae and rejects
a deprecated queue notice. A clean build needed about 3.2 GiB of
temporary storage and 110,000 files including the source tree.

### For Humans — a powered-down transmitter recovered on hardware

The external-only test now passes on a T6041 with one direct USB4
sink. The hardware build carried the idle budget and saved-state
changes on the earlier integration driver. It predates the later
Type-C and shared-output changes on this branch.

One kernel offer led to a single HPD assertion. The desktop selected
5120 by 2160 at 71.998 Hz in SDR. A temporary color change selected
10-bit RGB PQ at the same 849.25 MHz pixel clock. A camera confirmed
both test patterns in each mode.

With the panel still active, the compositor disabled only the external
output. About ten seconds later the transmitter accepted zero lanes
and zero rate and completed the link change. This was the point after
which the previous driver rejected the same mode before power-on.

The next capacity check passed. During power-on the controller accepted
HBR3 and four lanes again. The programming checks passed on the new
link. The external modeset succeeded once, with the same uncompressed
timing, PQ and native EDID. The camera saw both patterns again. The
USB4 peer and source claim stayed the same throughout. There was no
new HPD request, manual transmitter request or second offer.

This isolates display power management while the host stays awake.
System sleep can involve both CRTCs and the compositor's own restore
transaction. It needs a separate physical test.

### For Humans — restoring the requested color on a narrower link

A 148.5 MHz mode needs 3564 Mb/s in RGB8 and 4455 Mb/s in RGB10,
before clock margin. Two HBR lanes provide 4320 Mb/s. The same
timing therefore distinguishes a check of the default SDR mode
from a check of the saved PQ mode.

The two-output guest at 243d724f18a1 with host eb41f98ad7ae passes
103 cases, including 24 display restore tests. After a completed
idle shutdown, the HBR2 pair retained the HDR request. The HBR
pair and a separate stale EDID case restored the panel alone and
cleared the external assignment, metadata and colorspace. A blob
represents EDID presence. These tests cover the DRM decision only.

Three local controls changed one decision at a time. Treating the
saved output as SDR made both panel-only cases fail the joint commit
with EINVAL. Ignoring the EDID generation broke only the stale case.
Removing the saved budget broke only the successful HDR case.

### For Humans — an EDID restriction lost between probes

The DCP can replace its timing table independently of a DRM probe.
This driver cannot program 4:2:0. A test receiver advertised 4K60
as 4:2:0 only in its CTA extension, while the timing table included
an RGB choice. The first probe correctly omitted it. After a second
table arrived, a desktop request for the same RGB mode succeeded.

The local guest fixture used Linux's EDID parser, synthetic CTA
blocks and the normal TimingElements callback. It tested the interval
before a second probe. The old driver accepted five invalid requests
and two saved-state restores. With 66f78c75addb the requests returned
EINVAL and the restores kept the panel active alone. All 15 cases
passed. They included a fractional clock, different sync polarities,
a newly listed mode and multiple restricted video codes. RGB remained
usable when 4:2:0 was optional or belonged to another timing or an
earlier display service.

These local cases supplement the 103 standard guest tests. The change
preserves an existing restriction. It does not enable 4:2:0 or establish
a cause for any physical display issue.

### For Humans — display identity and late timing updates

A disconnect need not arrive through the firmware callback. The
driver can also report one directly, including when it discovers a
different display owner on wake. A rapid reconnect can keep the
same AV service. Retire the previous EDID generation at that point,
before notifying DRM. Leave a continuously retained tunnel alone.

In a local arm64 KUnit guest, three cases failed on a160faead2cc.
A permissive replacement inherited a restriction, a restrictive
replacement inherited permission and a reply spanning a disconnect
was accepted. With dd91a90cd1f4 the guest discarded that reply and
read the current EDID on the next probe. A repeated positive level
still used one read. The fixture substitutes the AV transport and
the outgoing hotplug notification. It uses the Linux EDID parser,
synthetic CTA data and the normal timing property callback. All
33 local cases passed. They also passed on the standalone
usb4/dcp-modes series at 42fd00bfc1df.

For the standalone build, take drivers/gpu/drm/apple from the series
and the remaining tree from the Gravity integration at 1ebf7621b8b1.
The isolated bits/200-dcp base lacks required RTKit and Rust code.
The seven patches apply to d6ebd54fbec7 in order. This series covers
mode selection, table lifetime and display identification. USB4 host
policy and tunneled source management are separate.

The standard display guest at 6e29087ec1ba with host eb41f98ad7ae
has 107 tests in seven suites. Four new tests cover a saved display
state when a table arrives. An empty reply from an earlier route
must leave the current table intact. The other three start with
a working 4K60 RGB mode, idle the link and replace the table. They
model the cached CTA bitmap directly. Only a current 4:2:0-only
restriction on the requested timing should drop the external output.
A different timing or an earlier EDID must allow both outputs.
In four independent local controls, changing just the corresponding
decision broke only the expected test each time. These checks do
not measure physical resume behavior.

### For Humans — finding the AV service before Type-C assignment

The controller description determines the external AV service slot.
On the 26.6 layout that moves DPTX to 0x2c, the service for EDID can
appear at 0x2a on attachment. Check the layout and RTKit advertisement.
A Type-C engine can be ready for messages before a PHY has been
assigned. The previous lab code required a PHY to choose the slot.

The standalone series at e3d8c972415b adds this routing as its eighth
patch. It also checks the owner before dispatch and applies the normal
compact service replacement policy at the relocated slot. It preserves
the regular endpoint wait while allowing the new service to arrive
later. The lab at b6f653c4e2cf keeps its earlier handling of compact
teardown messages. The standalone series makes no new assumption
about generic notifications.

For a local emulation test, the Linux AV driver received synthetic
endpoint advertisements, service announcements and EDID responses.
The fixture replaced the transport, service startup and wait. It ran
the service matching and response checks. All 25 cases passed. Both
an in-flight replacement and replacement followed by reuse of the
original channel invalidated the old reply. Without the generation
test, four cases accepted an obsolete reply. Removing the advertisement
test failed only the missing-endpoint case.

On the earlier lab selector the simulated unassigned Type-C controller
selected 0x28. A control using a distinct controller description with
the same transmitter slot also selected the wrong AV service. The
updated selector passed both. These are software checks. Only the
earlier related integration kernel has run on a physical display.
The normal guest recipe still runs 107 cases. The 25 local routing
checks use a separate fixture.

### For Humans — building with modules enabled

The standalone display series at e3d8c972415b and the display guest
sources at b6f653c4e2cf with host eb41f98ad7ae both link for arm64 with
CONFIG_MODULES=y and CONFIG_DRM_APPLE=y. The combined build also has
CONFIG_USB4=y and CONFIG_USB4_APPLE_SOC=y. Both passed modpost. These
are compile checks. No module was loaded and no image was installed.

For the standalone check, use the Gravity integration at 1ebf7621b8b1
with just drivers/gpu/drm/apple from the review series. Start from the
display guest configuration without the USB4 host dependencies or
the display tests. For the combined check, use the existing recipe's
source assembly and configuration. In both cases run olddefconfig.
Then use the kernel's scripts/config on the output configuration
before a second olddefconfig and a build of Image and modules.

    scripts/config --file "$out/.config" -e MODULES -e DRM_APPLE \
        -d KUNIT -d KASAN -d PROVE_LOCKING -d DEBUG_OBJECTS \
        -d DEBUG_ATOMIC_SLEEP -d DEBUG_LIST
    make O="$out" ARCH=arm64 CC=clang olddefconfig
    make O="$out" ARCH=arm64 CC=clang Image modules

Selecting CONFIG_DRM_APPLE=m instead fails modpost on both builds.
The unmodified Gravity display directory from d6ebd54fbec7 produced
the same four unresolved arm64 references in appledrm.ko with the
standalone configuration. The display series leaves that separate
packaging limitation unchanged.

### For Humans — a service that arrives after the first display probe

DRM can ask for modes before the AV service can supply EDID. Without
a new connector notification the desktop can keep using those initial
results. A replacement interface can also invalidate a previous read
while the display stays connected.

The display branch at 207a1ef229f5 publishes the compact service
after the start request has been sent successfully. This is a local
send result. The first successful EDID reply is separate evidence.
A probe with timings records its interest under the binding lock.
The next binding queues one connector notification and consumes that
interest. Disconnect clears it. Ordinary read errors do not schedule
retries. Firmware timings remain available without EDID.

In one arm64 fixture the Linux compact service handler received
synthetic announcements. The transport tried an EDID read while
sending the start request. On the old code this reached the command
path even when the simulated start failed. Five of 31 checks failed.
All 31 passed after moving publication to the started callback,
including a different service unit and a later valid replacement.

A second fixture tested how the desktop would learn of a change.
The old driver missed seven notifications. The 51 cases include
repeated probes, changing interfaces during a read, a rapid reconnect
and the real hotplug worker with external delivery replaced. The
standalone driver also marked an unassigned connector BAD in two
cases. It now checks the CRTC assignment under the connection mutex.
The recovery signal remains available for a lost assigned mode.
All 51 passed on both branches.

The standalone series at 56d7f7ed23ad has eleven patches against
d6ebd54fbec7. Both arm64 images linked with Apple DRM built in.
The normal guest with host eb41f98ad7ae runs 111 cases, including
four new tests of compact service binding. Omitting the refresh
broke the two cases that need it. Keeping interest across display
loss broke the disconnect case. Keeping it after the first refresh
broke the repeated binding case. The local fixtures overlap this
suite. These tests do not establish the order of events on hardware
or predict a physical wake result.

### For Humans — the display path disappeared after wake

The same lab build that restored an external-only blanking interval
also went through one system sleep with the direct display attached.
The kernel reported a successful suspend. The external screen stayed
dark on wake. The bounded observer saved its records and closed before
the desktop could finish verification. There is no wake camera result.

The desktop had disabled both outputs before suspend. After thaw its
new request reached both CRTC enables. All three capacity checks
accepted HBR3 on four lanes. The external driver selected 5120 by
2160 at 72 Hz with 10-bit RGB and PQ. That establishes the mode
request. It does not establish presentation.

A negative display callback during the modeset was ignored. About
192 ms after entry to the external modeset the connection manager
lost the DP OUT adapter and stopped the source. The router stayed
present. The watched source completed withdrawal successfully. No
further display hotplug callback, DRM connector notification or route
release appeared in the capture. A new source appeared 2.77 seconds
after the stop. The experiment had limited automatic offers to the
initial attachment, so there was no offer for this source.

The external flip timed out. The first physical unplug was more than
five minutes after the source loss. Even after the replug the desktop
still assigned the external output and the old claim held the route.
A temporary panel-only layout took about 31 seconds. The CRTC,
connector and plane each logged a commit wait timeout. Once the
external disable began, the route and source watch were released
within 7 ms. The primary panel and saved layout survived.

Test confirmed source withdrawal independently of the modeset
callback. A transient callback alone cannot establish path loss.
Also test an outstanding flip and a replacement offer while the old
scanout drains. These observations do not identify why the remote
adapter went away or show how an automatically offered replacement
would have behaved.

### For Humans — disconnect and pending flip on watched source loss

After successful withdrawal, 59194c8d51af updates the connector even
if no further low callback arrives. It schedules the existing fallback
for an outstanding flip. A high callback cannot revive the old route
while it drains. The desktop still owns the disabling commit. The
driver checks the CRTC and hardware completion before releasing the
route and handling a pending offer.

The guest recipe now pairs 9cb32a626961 with host eb41f98ad7ae. All
113 cases passed with KASAN and lockdep, including 34 in the display
resume suite. The two new cases start with a panel and an assigned
external output. One masks a low during the modeset. The other reports
it before a final flip is installed. Each needs a single disconnect,
completion of the flip and protection against a late high. Removing
either the fallback or late high check failed both cases. Emitting a
duplicate notification failed only the second case. Acting on the
masked callback failed only the first.

A separate local fixture connected the Thunderbolt and display
tests inside the same guest. It used a simulated host, switch,
transmitter calls, GPIO and mux, and counted connector notifications.
It ran the connection manager's source and listener code, the
display loss and release workers and a real DRM disabling commit
using the Apple commit tail. No physical devices were assigned.

Before the change eight of twelve cases failed. The four that must
leave the connector alone already passed, covering a failed withdrawal,
a stale watch, loss on a different path and a quiet suspend stop.
All twelve passed with the change. An early offer waited for disable,
a later offer worked after release, and only the latest live offer
was prepared. A failed mux release prevented reuse. This checks the
driver handoff in isolation. The fixture supplies the disabling
commit and does not predict a compositor's response or confirm
physical link training after wake.

### For Humans — live removal and same-boot reconnect on build 54

A private build with the withdrawal fix and the per-flip fallback
used the same direct route as build 53. The first connection and
the reconnect each permitted one kernel source offer. Automatic
offers were then turned off. Neither connection needed a transmitter
command from userspace, an EDID override or a desktop layout request.

| From source start to function entry | First connection | Reconnect |
| --- | ---: | ---: |
| HPD assertion | 5.975 ms | 2.840 ms |
| Tunnel active | 529.879 ms | 507.013 ms |
| External modeset | 2219.026 ms | 2256.042 ms |

Both runs read the native EDID before selecting a single uncompressed
5120 by 2160 mode at 71.998 Hz, 10-bit RGB over HBR3 on four lanes.
The desktop initially chose SDR. A temporary color request
selected PQ at the same timing. On reconnect the first mode was
already PQ. New source and claim IDs, a new EDID read and optical
pattern transitions were verified. The primary panel stayed at
120 Hz. No flip or commit timeouts or PCIe or DART errors were seen.

The display was powered down while showing PQ. The hotplug worker
started 71.171 ms after the driver requested HPD low. The confirmed
withdrawal path ran at 84.609 ms. There was only one hotplug worker
invocation. The external CRTC disable began 2844.989 ms after that
worker started. The mux was released 8.676 ms after disable began,
following the hardware completion notification.

This was an ordinary removal. The display callback arrived before
withdrawal completed and the delayed flip worker did not run. The
test checks that a delivered low still works and does not produce
two notifications. The missing callback and stalled flip seen on
system wake remain to be tested on hardware. A full router removal
also differs from losing only DP OUT behind a live router.

### For Humans — disconnect timing across ten more boots

Builds 41 through 49 and 54 recorded both the disconnected hotplug
worker and the external CRTC disable on the monotonic trace clock.
The delay varied from 2.837 to 3.723 s. On build 54 the DRM helper
reported 55 hardware completions during this interval. The longest
gap, including the endpoints, was 133 ms. These calls cover the whole
device and do not prove that a particular flip completed.

Applying the [Mutter disconnect policy][disconnect-policy] and
[GLib rounding][timer] from the build 40 analysis to each worker
entry put all ten disables 18.8 to 23.2 ms after the predicted
deadline. The median was 21.4 ms. These are function entries.
Earlier journal estimates include the delay to log receipt.

The prediction assumes the same timer alignment across sessions,
prompt handling and no renewal. In the closest case the desktop
had 66.4 ms from worker entry to start the timer before rounding
would add a second. These traces did not include connector queries.
The result supports keeping a replacement offer pending through the
old disabling commit without assuming a fixed desktop delay. It
does not establish why the USB4 path disappeared during wake.

### For Humans — automatic display ownership without manual lab commands

The display series through 3e40b256afa9 accepts tunnel requests
from the USB4 listener. It drops the manual command and status file,
the legacy board-specific wake path and the HPD, rate and RGB8
overrides. Normal 8-bit RGB selection still uses the SDR candidates.
The host remains opt-in. The opaque setup arguments, host restrictions
and the original platform PHY diagnostic are still present.

A display claim now has a per-output sequence independent of the
source ID. A suspend can interrupt the interval between claim and
preparation. A new claim for that source must reject delayed cleanup
from the earlier one. Release still waits for hardware completion.

The [guest script](tools/test-display-stack.sh) pairs this revision
with host eb41f98ad7ae and checks the linked image for the listener
and the absence of the retired controls. All 113 cases passed on
arm64 under KASAN and lockdep. A separate local fixture exercised
15 cross-driver cases, including release before preparation, a stale
release, the last valid claim and exhaustion. It uses simulated
GPIO, transport and display replies. Its additional test-only stack
warning is confined to the fixture.

The paired tree linked an arm64 Image with modules enabled and
KUnit off. The standalone display directory also built with USB4
off. The private hardware kernel is unchanged. The earlier hardware
observations do not test this cleanup.

### For Humans — single opt-in on the host

The [guest script](tools/test-display-stack.sh) now pairs display
3e40b256afa9 with host 8c52b18de89a. The new dp_tunnel option defaults
to off. It gates preparation on the measured controller. There is no
runtime offer window, manual host attribute or PHY retry command.
The earlier private kernel still has its own test policy.

All 113 tests passed in a fresh arm64 guest. The script checks for
the new parameter and six required functions and rejects 12 retired
controls. A separate run added 15 simulated handoff cases. All 128
passed. No physical test used these public changes.

With Apple DRM built in and KUnit disabled, the combined 16 KiB
configuration linked both with the USB4 stack built in and with
USB4, the Apple host and CIO4 PHY as modules. The latter omits the
experimental path. Building Apple DRM itself as a module failed on
both this pair and the unmodified Gravity integration at 1ebf7621b8.
The module link lacks can_set_direct_map, set_direct_map_invalid_noflush,
set_direct_map_default_noflush and dcache_clean_inval_poc. The standalone
Gravity display topic also depends on other platform topics for RTKit.

### For Humans — the DP function of a shared PHY

A device tree can list several PHYs for one display engine. The old
lookup used the first provider and ignored the function number. It
accepted a USB3 function on the expected controller and rejected a
valid second DP entry. Look up dp-phy by name, check its DP selector
and match its provider to the connector. The host and display now
use the same check for a unique, reciprocal graph link. The paired
guest recipe verifies that the two headers match before building.

The first simulated comparison had 121 cases. The display lookup
accepted 21 unexpected paths and missed one valid path. Seventeen
of the 21 also had a valid host lookup. A malformed port with a
non-endpoint child triggered a warning. Selecting the named function
left 11 discrepancies. Sharing the graph check resolved all 11 and
removed the warning. These counts concern lookup, before power,
resource and clock checks. They do not explain loss on a live link.

An extended local guest checked both lookups and actual listener
registration with simulated crossbars on 163 paths. The 112 synthetic
cases include multiple PHYs, asymmetric wiring, duplicate ports and
disabled containers. The remaining cases model 30 controller positions
from ten saved Linux device trees and 21 enabled variants of assigned
routes. The variants are simulations. All 163 matched and the other
113 guest tests passed.

### For Humans — a replacement on system wake

Build 54 went through one system suspend with the direct display
active. As on build 53, the desktop disabled both outputs before
sleep. The first restore selected the external 72 Hz mode but the
controller logged a failed link preparation and a negative hotplug
callback was ignored during the modeset. The connection manager
then reported DP OUT unavailable. The USB4 router stayed present.

This time, successful source withdrawal led to a connector event.
The delayed vblank worker ran once. Entry alone cannot identify
which completion delivered a flip. No flip or commit wait timed out.
A new offer arrived while the old scanout was still assigned. The
replacement waited until after the disabling commit reported hardware
completion and the previous route had been released.

| Linux function entry | Milliseconds since host thaw entry |
| --- | ---: |
| First external modeset | 941.482 |
| DP OUT unavailable | 1079.736 |
| Disconnect hotplug work | 1117.997 |
| DP OUT available | 3855.492 |
| Replacement offer at display | 3858.340 |
| Old CRTC disable | 4490.326 |
| Mux release | 4495.439 |
| Replacement activation | 4495.460 |
| HPD high request | 4501.865 |
| Tunnel active | 5030.939 |
| Connected hotplug work | 6698.794 |
| Replacement modeset | 6743.473 |

The loss and return handlers ran within 51 microseconds of the
corresponding host event entries. The 2776 ms between them preceded
the hotplug worker for the return. The desktop delay overlapped that
gap. Disable started 22 ms after the deadline predicted by the earlier
timer model. The replacement waited 637 ms from offer to mux release.
Its 2242 ms from HPD high to mode entry falls between the two ordinary
starts on this boot, 2213 and 2253 ms. These times exclude system
sleep and do not measure time to the first visible frame.

Both outputs were active after unlock. A new source and display
claim drove the same native three-block EDID at 5120 by 2160 and
71.998 Hz with uncompressed 10-bit RGB, PQ and BT.2020. All 18 link
checks accepted HBR3 on four lanes. USB4 retained two 20 Gb/s lanes
in each direction with PCIe unauthorized. A camera confirmed changing
pixels. No replug, layout request or manual transmitter action was
needed to recover the desktop.

The original checker rejected the relative order of two independent
platform callbacks. On build 53 the DRM state check preceded host
thaw. This time it followed thaw by 88 ms. A separate review of the
same capture checked both paths before input work resumed, the new
owners and the release sequence. It rejected 41 inconsistent variants.
The original verdict is preserved.

The private kernel permitted offers for twelve seconds after wake
and used an indefinite receiver timeout. Its driver and policy differ
from the public pair. This is one recovery. The reason for the loss,
repeatability and behavior under normal policy remain open.

### For Humans — a finite receiver deadline during replacement

Before the wake trial, the earlier loss and ten ordinary removals
suggested the new offer might precede the old disable by roughly
0.1 to 1 second. An isolated arm64 guest tested the receiver worker
with its usual twelve-second deadline while the old route was busy.
The fixture provided the hardware replies, a callback counter and
a disabling commit. It exercised the real workqueue and timeout.

Both short and long holds accepted the replacement after release.
Cancellation and expiry before release prevented stale startup.
Expiry after the new HPD high withdrew the untrained path, dropped
the claim and left the panel active. The 113 regular and 20 local
handoff cases passed. No guest device had access to physical displays.
