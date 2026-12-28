# For Humans — DisplayPort resume on a retained USB4 router

A controller can accept an old timing while reporting that the display
link is down. A successful timing request and a usable lane budget are
insufficient evidence of a working stream.

## Linux observations

The comparison uses earlier private lab builds on one direct route.
Include transitions with an external power-off and power-on, the same
mode on both sides and no intervening DP OUT loss or new HPD request.
The mode was 5120 × 2160, 849.25 MHz, 71.998 Hz, uncompressed RGB10
with PQ. A wake where Linux never tries to power the output back up
cannot answer this question.

| Transition | Count | Time to select mode after power-on | First link result |
| --- | ---: | ---: | --- |
| Display-only blank, 0.46–10.68 s | 4 | 9.5–82.4 ms | Up |
| System sleep, 8.67–81.52 s | 4 | 83.9–84.8 ms | Up |
| System sleep, 136.67 s or longer | 8 | 574.1–582.0 ms | Down |

Three software revisions appear on both sides of the sleep split.
Every longer sleep in this sample had a link preparation failure
564.7–573.6 ms after display power-on. The failure preceded the mode
request. The controller reported a low during the modeset and the
requested timing with link down. The connection manager then lost the
DP OUT resource for 2.71–2.78 s. There was no corresponding DP OUT
loss after any of the shorter sleeps. A retained transport alone
does not guarantee that the desktop restored a working display.

The first logged interface close followed power-on by 2.75–3.50 ms
in all twelve system wakes. The shorter wakes reported a plug
80.03–80.31 ms after that close. The longer wakes reported a
preparation failure 561.73–570.54 ms after it. In every failure the
pipeline then reported a power-down **3.77–4.71 ms before Linux chose
the old timing**. Changing that choice cannot prevent this earlier
failure. Two earlier function traces include rate and lane requests
during preparation. Request entry alone does not show which settings
the transmitter accepted.

In one long wake the replacement source appeared before the old
display claim was released. It waited about 637 ms for the old claim
to be released. The new HPD request preceded the last mode entry by 2.24 s.
These intervals use function trace timestamps. The total from router
thaw to the last mode entry was 6.74 s. No measurement here dates
the first visible frame.

System sleep duration is estimated from time excluded by the monotonic
clock. The table and the preparation intervals use kernel message
source timestamps. The comparison uses one display, different builds
and several recovery policies. It cannot identify a timeout, the
component responsible, or a universal sleep threshold. Do not infer
a delay or a display quirk from these observations.

## A long awake control

A later private Linux control kept the host awake and the panel active.
It disabled only the external logical output without changing the saved
profiles. The display source and claim stayed in place through the
blank. Both rate and lane count were accepted as zero and the link
change completed. Re-enable began 150.353 seconds after that completion.

| Event after power-on | Earlier short control, ms | Long awake control, ms |
| --- | ---: | ---: |
| HBR3 rate accepted by Linux | 8.904 | 8.725 |
| Change completion response | 19.353 | 19.207 |
| Four lanes accepted by Linux | 21.528 | 21.373 |
| Preparation failure | absent | 566.047 |
| Same 72 Hz RGB10 PQ mode selected | 82.359 | 575.270 |

The short control spent only 0.592 seconds at accepted zero. In the
long control the controller again reported the selected timing with
link down. The remote DP output disappeared 713.168 ms after power-on.
The observer stopped on the resulting ownership change. All 7,450
graph entries were accounted for across sixteen CPUs. A separate
observed restart restored the desktop, and a camera verified two
changing pattern states.

System sleep was unnecessary for this failure on this setup. Inspect
link reacquisition after display inactivity before attributing it to
system PM. Accepted transmitter commands alone do not establish
physical training. This test does not identify a universal inactivity
threshold or the component responsible.

A second awake control added three reads through the private kernel's
guarded input-status interface. The checks succeeded on the active
route, after accepted zero rate and lanes, and after 150 seconds
immediately before restore. They covered live adapters, power domains,
the expected divider, clock-ready bit and released clock state. The
same pending-event value was returned throughout, without rearm or
acknowledgment. These checks cannot establish all physical clock
properties or AUX delivery.

Preparation still failed at 563.382 ms after re-enable, following
150.391 seconds at accepted zero. The remote output disappeared for
2.766 seconds. A brief source-offer window opened after the first source
loss let the next normal activation acquire a new source and claim.
The recovered mode was selected 6.580 seconds after first power-on.
A camera then confirmed changing pixels. This control used no relay
or cable action. All 7,234 graph entries were accounted for. A separate
router CLx-disable test is unwarranted while this Apple HiFi route
already bypasses the Linux CLx-enable path.

## Check the link again on a modeset retry

After the first failure on resume, the tunnel is already marked
asserted. Previously a later modeset ignored the same final low,
reported a good link and submitted another frame. Track the last
callback on later modesets of an attached tunnel too. A later high
can still confirm a mode, and native outputs retain their behavior.

Five of ten simulated DRM retry cases failed before this change.
All ten passed with it. A separate check exercised all 31 callback
sequences up to four levels for eight combinations of tunnel,
presence and command outcome. The physical control above used the
older kernel. It demonstrates the low callback during an ordinary
modeset and does not validate this fix on hardware.

## A physical failure during an ordinary modeset

A later private build included the final-callback check from
554c0bb9963d and a passive tracepoint at the mode decision. The
host stayed awake. The panel stayed active. The external display
used 5120 × 2160 at 71.998 Hz with RGB10 PQ before and after the
blank. The rate and lane count were both zero for 150.384 seconds.

| From the first power-on | Observation |
| ---: | --- |
| 21.509 ms | The transmitter accepted HBR3 and four lanes |
| 564.857 ms | The controller reported link preparation failure |
| 575.217 ms | Linux requested the original timing and color |
| 576.714 ms | Linux returned `-ENOLINK` despite a successful controller reply |
| 750.261 ms | The USB4 connection manager lost the remote DP output |
| 6594.382 ms | The replacement claim selected the same timing and color |
| 6839.993 ms | The replacement modeset returned success |
| 6848.469 ms | The first ordinary external frame completed |

Each elapsed time uses the power-on marker in its own clock domain.
The controller delivered a low during the first modeset. Linux
invalidated the mode, scheduled a fallback vblank and reported bad
link status before losing the source. No ordinary external frame
was submitted between the failed attempt and the successful modeset.
All 15,135 trace entries were accounted for, including 7,523 frame
events across both outputs.

The remote output was absent for 2.770 seconds. A bounded offer
window after loss let the next activation take a new source and
claim on the same router. DRM link status stayed bad across the
replacement, even though two external frames completed and a later
camera check saw two changing patterns. The check requiring good
link status timed out. A frame completion gives no precise time
for visible recovery.

The [DRM connector contract](https://docs.kernel.org/gpu/drm-kms.html#standard-connector-properties)
expects an atomic client to reset link status to good when retrying
a failed modeset. Check the client request separately from the mode
result. These observations validate rejection of the failed attempt
on one private build. The preparation failure still precedes the
modeset and its cause remains open.

## Separate atomic link status from video recovery

Fourteen extra guest cases exercised the DRM atomic property setter,
commit tail and display driver with simulated controller callbacks.
Each case started with a failed ordinary enable and a bad link.
The panel stayed active with good status. Both SDR and RGB10 PQ
produced the following results.

| Next request | Mode attempted | Frame submitted | Final link status |
| --- | --- | --- | --- |
| Retain assignment and omit reset | No | No | Bad |
| Retain assignment and request Good | Yes | Yes | Good |
| Release and reassign without reset | Yes | Yes | Bad |
| Release and reassign with reset | Yes | Yes | Good |

The table assumes the next mode succeeds if attempted. A final low
on any of the three retries withheld the frame, reported hotplug
and left the link bad. A test-only reset left the live property
unchanged. Resetting the assigned connector without allowing a
modeset returned `-EINVAL`. The replacement cases modeled a new
claim after disconnect. They used the same connector object.

A separate offline check built atomic requests using upstream
Mutter 50.7. Its native backend assigned the connector without
requesting Good. A local change added that property when enabling
a connector observed Bad. Twelve synthetic request cases per
version covered missing properties, enum mapping, mixed outputs,
disable and request errors. This checks the contents of a scheduled
modeset. It cannot establish when a desktop will schedule one.
The change was never installed on the machine used for the trace.

## When a replacement needs a new offer

Two long sleeps on one private build show why it helps to separate
the first link failure from the recovery path. Both used the same
direct connection. These times are in milliseconds after Linux logged
the end of suspend. They use a different origin from the router trace.

| Event | First wake | Later wake |
| --- | ---: | ---: |
| Display power-on entry | 175.2 | 85.1 |
| Link preparation error | 740.5 | 650.9 |
| Selection of the previous mode | 749.3 | 661.8 |
| DP OUT lost | 887.5 | 787.3 |
| DP OUT available | 3663.3 | 3556.7 |
| New display request completed | 4308.6 | — |
| HPD high request completed | 4310.6 | — |
| Receiver capabilities | 4838.7 | — |
| Next mode selection | 6551.2 | — |

During the first wake a temporary policy allowed the host to offer a
new input to the display driver. The later wake occurred outside that
window. No corresponding request appeared in the Linux log. The host
had recorded a new source but the display controller had no claim.
The panel was active and the external output unassigned. The private
receiver worker can switch to a single check per invocation without
logging each timeout. Silence cannot establish receiver readiness.

This series offers each new activation on the supported route when
explicitly enabled. A separate guest test used a simulated host and
the Linux source registry. Three successive activations prepared
three sources, including when the consumer registered late each time.
Withholding the last offer left two prepared sources. A failed or
omitted middle attempt still allowed the next activation. Each
prepared source saw a single loss and stale IDs were rejected. These
tests cover delivery and ownership. They do not exercise the physical
clock or the receiver.

Two additional guest runs combined the Apple display worker, DRM
suspend and resume helpers, the display PM notifier and the USB4
source registry. The platform and controller replies were simulated.
Both connection manager versions passed eight scenarios of two cycles
each. A replacement could arrive before saving the display, before or
after DRM restore, or after the PM notifier. Only the latest waiting
offer was used. An unchanged source remained in place across an
aborted sleep. With no offer, the panel returned alone. A later offer
could still restore the second output.

## A timeout can change the next input

The router advertises two DP inputs. On this platform the driver can
supply a source clock only for the first. In nine earlier Linux records
the first input timed out. The connection manager then chose the second
input for the available output. Allocation failed in each case. These
records show the choice of input. They do not identify the cause of
either failure.

A driver that declines the second input after activation is too late
to prevent resource allocation. Let the host exclude an unsupported
input before creating a tunnel. This restriction applies only when the
Apple source clock path is enabled. Ordinary host inputs, downstream
sources and tunnels discovered at startup keep their existing behavior.

A separate arm64 guest ran the Linux pairing loop with simulated
adapters and allocation results. In eight of eleven scenarios it
previously chose or tried the second input. This included a recovered
first input appearing later in the resource list. All eleven passed
after filtering. The other three covered a downstream source, an
unrestricted host and the Apple driver with the opt-in disabled.
These tests do not establish physical dock recovery.

## When two outputs overlap

The output from a failed tunnel can remain in the resource list as a
new output arrives. Previously the older output could prevent the host
input from being queried again. Blindly adding that input back would
allow it to pair with the same output that just failed.

Query the timed-out host input when a new output arrives. If available,
put the input immediately before that output and consider only later
outputs for this input. This also lets another source use the output
first and hand it back. A new input event or a successful tunnel start
restores ordinary pairing order. An immediate allocation failure waits
for another event. No delay or monitor identity enters the decision.

Six of eighteen simulated pairing cases failed before the change. A
second group followed ownership across eight sequences, including a
downstream source releasing an output and a second receiver timeout.
All 26 passed with the revised order. Only the resource list traversal
test is in the tree. The other checks used a separate guest fixture
with simulated hardware. The physical effect remains untested.

## What the driver can do

Use the last hotplug callback during the first modeset of a retained
tunnel. A low followed by a high can reconnect once the modeset
succeeds. A final low rejects the stream and requests link recovery
through DRM. Keep the connector assigned until the connection manager
reports loss. Skip frame submission on a failed tunnel modeset and
complete the outstanding flip using the vblank fallback.

The in-tree multi-output tests cover callback ordering and recovery on
a subsequent modeset. Separate VM tests supplied synthetic controller
responses at the modeset and frame submission boundaries. Before the
fix, a terminal low, a high followed by a low, and a rejected command
all allowed a frame through. With the fix all three reported a bad
link, left the panel active and drained the flip without a frame.
Reassertion, a single high, no change and a normal modeset remained
usable. These tests leave the physical cause open.

## A mode can change while the command is pending

A display can still have enough bandwidth after the controller has
removed the selected timing or color. Check the current table after
the mode request returns. Require the same timing, color identifier,
format, depth, range, colorimetry and transfer function. A different
preference or score alone leaves the programmed pair usable. For PQ,
check the current display attributes and the EDID generation again.

Two in-tree tests cover SDR and HDR confirmation. In a separate guest,
a simulated controller supplied updates during an atomic retry from
bad link status. The earlier code submitted a frame in nine cases
where the data had changed. These included an empty timing table,
a reused color identifier with different depth, a new display
service and loss of PQ support. All 24 retry and update cases passed
after the fix. A reduced two-lane HBR link still carried the 1080p60
RGB8 control. At a 148.5 MHz pixel clock, RGB8 needs 3.564 Gbit/s
and RGB10 needs 4.455 Gbit/s before margin. Two HBR lanes provide
4.32 Gbit/s after 8b/10b encoding. Only the RGB8 mode fits.

The extra guest cases use an instrumented command boundary. They are
separate from the published test count. They establish a software
failure mode. We have no evidence of these replacements during the
physical wake failures.

## Retraining, probing and the first modeset

A connection can stay up while its capacity changes. A link with
fewer lanes or a lower rate can stop carrying the current stream.
Use the completed rate and lane pair. Treat a pair being changed as
provisional. If the active stream no longer fits, invalidate it and
ask DRM to recover. Leave selection of a new mode to userspace.

Conversely, probing while capacity is missing can leave the connector
with an empty mode list. Record the lowest requirement of the filtered
modes for each lane count. Notify the desktop when a mode becomes
possible. The test at 1366 pixels and 143.110 MHz illustrates why
lane count matters. RGB10 fits one HBR2 lane. With the same payload
on two HBR lanes the extra line padding takes it over the limit.
An RGB8 choice fits both.

When DRM drops a saved active mode to keep the panel available, no
external mode command runs. After resume, compare the saved claim to
the current watched source and check that the output is still connected
and unassigned. Request a probe under those conditions. A blanked
output, a different owner or an already restored mode needs no such
notification. A probe or an early HPD high can precede the first
actual command. Keep the last-HPD check through that command.

Additional guest tests reproduced lost notifications after dropping
a saved mode and frame submission after a final low. The corrected
driver passed 16 saved-state cases, nine deferred modesets and seven
early-high cases. The latter two groups used simulated controller
responses. The saved-state and deferred cases substituted an owner
for the USB4 source. The tests exercise Linux callback ordering.
They cannot identify the cause of the physical link failure.

## Check the path before a new frame

The connector can still report connected while the transmitter is
inactive or the driver is withdrawing HPD. A color matrix command
can also finish after a bandwidth reduction invalidated the mode.
Check the active path just before asking the controller to start a
swap. A saved idle budget can help select a future mode. It cannot
carry the current frame.

An extra guest test exercised the C flush, Rust command engine and
the continuation after a matrix update. The test recorded requests
in place of the transport. Nine of twenty cases issued an unexpected
swap start before the check. The four conditions below each affected
the direct and delayed paths.

* Both the link rate and lane count went to zero.
* The transmitter deactivated.
* HPD withdrawal was pending.
* HPD withdrawal failed while the driver kept the claim.

A bandwidth reduction during the matrix command accounted for the
ninth case. All twenty passed with the check. The healthy tunnel,
native output and completed retrain still issued one request each.
A completed withdrawal or a disconnect suppressed the request on
both revisions. These tests cover the decision to start a new swap.
A swap already in flight has its own completion and lifetime rules.

## A rejected frame request

The controller can reject swap start before the frame has an ID.
The flush continuation must inspect the result before associating
the staged frame with the returned ID or sending swap submit.
An invalid response length also produces an error through the parser.
The existing skipped-flush path completes that flip and releases its
staged references. A successful ID of zero remains valid.

A temporary guest transport exercised seven controller profiles, direct
flushes and continuations after a color matrix update. Four error cases
per path submitted a frame despite rejection or an incomplete response
before the fix. The corrected engine passed all 84 combinations of
profile, path and reply. Another 84 cases included an older pending
frame and checked framebuffer references, scanout and flip ownership.
These tests simulate replies. They do not establish which replies
occur during a physical wake.

## Preserve the previous bandwidth grant

A connection manager reserves capacity before a display has made its
first bandwidth request. That reservation can exceed the grant the
adapter reports to the graphics driver. Rewriting a 25,920 Mb/s
reservation on a failed first request with 250 Mb/s units changed an
initial zero grant to 25,750 Mb/s in the guest.

Save the actual adapter grant separately from the capacity used for
admission. Restore that grant directly on failure while the tunnel
and allocation mode remain active. Using the successful-allocation
path for restoration can clamp the grant to a new link maximum,
change accounting mode and announce a tunnel change.

A temporary guest adapter exercised both directions and 250 and
500 Mb/s units. Forty of sixty cases made an unexpected decision
before the correction. All sixty passed after it. The final 76-case
fixture also covered a failed restore, a disappeared tunnel, disabled
allocation mode and an unavailable device. It retained the original
request error if restoring the grant also failed. The guest checks
capacity sources and allocation decisions without configuring a
physical link. It is independent of the first preparation failure.

## Failures before the first frame

The display request, the HPD assertion and the controller's connected
callback have separate outcomes. A connected callback can arrive before
a command returns an error. If withdrawal succeeds without another
callback, Linux still has to disconnect the output. Otherwise the old
claim waits for a disconnect that may never come.

Use the same completion path after source loss and after an activation
error. Block late connected callbacks, clear the old mode table and
advance the timing and EDID generations. A port may already have been
cleared, or never assigned. Both cases still need to discard properties
from the old request. The final chunk of a timing transfer from the
previous generation cannot repopulate the list.

A separate arm64 guest connected the Linux USB4 registry to the Apple
display worker. It simulated the host, mux, GPIO and controller replies.
Three error sequences left the old route occupied before the fix.
Five variants retained stale modes when a transfer preceded withdrawal.
After both fixes all 14 sequences passed. The tests covered a replacement
before loss handling and another while the old scanout was still active.
Pausing a nonblocking disable before hardware completion kept the route
reserved. Completion allowed only the newest waiting offer to start.
A failed withdrawal retained the old owner without a second attempt.

These are software ordering tests. They do not show that a hardware
wake encountered a command error. The in-tree test suite includes a
case for withdrawing before HPD and rejecting a late timing transfer.

## Power-on errors during an atomic commit

A synchronous commit may hold the DRM connection mutex when the
controller returns a power-on error. Calling the link status setter
there tries to take that mutex again. Pass the failure up to the CRTC,
skip mode and frame commands, and finish the pending flip through the
vblank fallback. Let the hotplug worker report the broken link.
A later modeset needs to retry power even if the CRTC stayed active.

Guest tests substituted controller responses at the transport
boundary. A test hook counted the direct setter with the mutex held
and intercepted it before lock acquisition. Continuing the old path
then exposed mode and frame commands after a power error. Five of
seven cases failed. All seven passed after the change, including
the retry. Separate runs exercised a native output and nonblocking
commits. Neither physical wake above logged this power-on error.
The earlier link preparation error is a separate condition.

## Compare recorded handler replies

Nineteen saved Linux restores matched the same 72 Hz RGB10 PQ mode on
a retained source. All eight with a display-off interval below 84
seconds linked. All eleven above 139 seconds failed first preparation.
This interval includes host suspend time and starts at the power-off
message. The four detailed controls above instead measure from a
completed change to zero rate and lanes. No sample falls in the gap,
so it cannot identify an inactivity threshold.

A wider comparison found 23 complete 13-exchange runs at the same
RGB10 PQ timing with a later explicit link result. Three failed.
Two successful runs on an earlier private build had the same recorded
requests and replies as the later failed wake. Eleven records were
fully logged. Each of the other two recorded only 64 of 80 bytes.
The matching bytes weaken a proposed explanation based on their
ordering or recorded contents. They cannot establish identical AUX
traffic, missing input bytes or sink state.

The [USB4 specification and Connection Manager Guide][usb4]
describe separate AUX and main-link power mechanisms. Section
10.4.15.1 of the November 2025 specification requires protocol-adapter
version 5 for the AUX-path sleep handshake. Record the negotiated
adapter version before attributing the failure to that mechanism.
The hardware label and an accepted HBR3 rate cannot supply that fact.

[usb4]: https://www.usb.org/document-library/usb4r-specification-v20

## Native integration candidate prepared

A new private native candidate derives from the complete reviewed
integration and uses its current frame ownership and completion paths. Its native configuration keeps 16 KiB pages,
Apple SPI/SPI-HID modules, signature settings and built-in DRM/USB4/CIO4.
The renamed SEP module remains modular.

The full native image, modules and device trees built. All 4,938
loadable modules have the expected arm64 ELF format, appended signature,
release and matching dependency inventory. The initramfs contains
1,316 modules, native SPI/SPI-HID and the existing protection rules.
The full source archive was checked before and after the build.
The EFI payload matches the built Image, release and notes.

A diskless virtual-machine run of that same native Image reached the
expected stop because no root device was supplied, with function-graph
tracing enabled. That
checks startup and tracing arguments. It cannot establish physical
Apple platform behavior.

The candidate board tree differs from the installed stock tree in
only the two properties adding the reviewed optional DP clock resource.
The Linux boot chain requires that matching tree. A separate trial
entry and an exact, reversible tree substitution preserve the existing
kernels, stock default and original Linux boot bundles.
Disposable-file tests covered replacement, partial restore, a failed
second write, changed contents, collisions and symlinks. A bounded
passive recorder is prepared for the initial physical startup.

This is preparation evidence. The candidate has not yet booted on
physical hardware, and the original retained-link failure is unresolved.

## Next comparison

The long awake controls above reproduced the preparation failure
without host suspend. The difference from the short control appears
after the rate and lane replies and before mode selection. Changing
the requested refresh cannot explain the first failure.

Compare a working source on the same display and cable. Match
timing, color and compression, and measure inactivity after a
completed change to zero rate and lanes. Compare the first AUX
request and response, sink power state, training and link status
with the order of clock restart, preparation, hotplug and mode
completion. Record any ownership change. Linux has no direct AUX
transaction log on this route. Successful transmitter callbacks
alone cannot show whether the receiver answered.
