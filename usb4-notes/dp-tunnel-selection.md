# For Humans — DisplayPort tunnel selection on CIO4

The goal is to drive a display according to its advertised modes and
the path's capacity, regardless of the monitor model or intermediate
Thunderbolt devices. This branch is a lab experiment.

## Baseline on build 27

An OWC Thunderbolt 3 dock and a Dell U4021QW both negotiated two lanes
of 20 Gb/s in each direction. PCIe authorization was held for the test.
Only the PCIe root was present. The connection manager activated the video
and both AUX paths from DP IN 0 to the second router's DP OUT. Both
adapters advertised HBR3 x4. The connection manager reported 36,000 Mb/s
available each way. Receiver reads timed out with the display controller
still disconnected. This established transport discovery only.

## Changes to test

* Resolve the DP OUT adapter from the connection manager's tunnel for
  the wired DP IN. Check the whole path under the domain lock. The
  activating state matters because training depends on the source clock.
  Keep the powered-domain checks and reject clock rates the lab has no
  programming sequence for.
* Remove the unconditional downstream adapter control write from the lab
  clock sequence. A setting observed on one display needs independent
  evidence before it can be used on another adapter.
* When USB3 allocation is estimated in software, preserve its full
  estimate and limit only the additional PCIe weight when HBR3 x4 fits.
  Calculate this at each link. Explicit PCIe and existing DP reservations
  still count. This does not guarantee quality of service under load.

The opt-in controls on this branch are thunderbolt.apple_dp and
dp_prepare. The older LG service does not drive this interface.
The hardware guards still limit the clock experiment to the front-left
j614c controller and four lanes at HBR2 or HBR3. The USB4 first-hop
timing configuration and the change to the adapter control write both
need hardware regression tests. Existing LG-only EDID and HDR helpers
are historical tools. They must not supply capabilities for other sinks.

## Offline validation

The bandwidth patch alone passed all 46 Thunderbolt KUnit tests on
three arm64 QEMU configurations. A separate test harness using the
lab lookup function passed 47/47 on each, including a direct display,
a different output behind a dock, an unplugged intermediate router,
an inactive tunnel, a missing tunnel and the wrong input. These tests
do not emulate the Apple PHY or measure physical video.

## First docked video with the lab clock on build 27

A temporary tool located the active output from the connection manager's
route and checked both DP adapters, the hardware power state and the rate.
PCIe was kept inactive. This test used the running kernel's lab display
controls and a guarded clock sequence. It did not run the new kernel
lookup or exercise the software USB3 estimate.

The receiver capability read completed about 26 ms after HPD assertion.
The controller selected 5120×2160 at 29.995 Hz with 10-bit RGB SDR, no DSC.
A camera confirmed that the two sides of a color pattern changed places.
The operator saw brief thin black horizontal lines. This was a picture
with visible defects.

The preferred real timing from the controller was 5120×2160 at 59.985 Hz.
Ten-bit RGB at its 703.75 MHz pixel clock requires about 21.11 Gb/s before
additional overhead. The tunnel reported HBR3 ×4 and 25.92 Gb/s consumed.
Both hops stayed bonded, with zero PCIe root errors and DART fault
interrupts over 90 one-second samples. The display ingress counter advanced
at about 10.24 million packets/s. Two camera tests failed to show the
expected pattern reversal. Returning to 30 Hz caused three stream
terminations before the camera verified the picture again.

Disabling the host's low-rate time packet source while both downstream
links used bidirectional high-precision timing did not by itself recover
the 60 Hz picture. Neither packet counts nor a successful modeset are
sufficient to declare a display test successful.

During a subsequent live restart of time synchronization on the first
hop, the Apple Thunderbolt coprocessor reported an assertion. The
restore writes were attempted, but readback timed out. Further
configuration reads also timed out, including at the host. Testing
stopped before any change to the second hop. Do not repeat this
sequence on a live link.

Unplugging the upstream cable removed both routers, the Thunderbolt
domain and the PCIe root. The coprocessor failed to acknowledge shutdown.
Linux continued teardown and all four controller and five PHY power
domain clients reported suspended.

The display controller still reported an active connector after unplug.
Lowering HPD released the display route. The original display settings
and automatic authorization policy were restored without a reboot.
A fresh attachment is still needed to verify controller startup.

These observations do not isolate a cause of the display artifacts or
establish that the bandwidth accounting change affected the test.

## Direct display comparison on build 27

After unplugging the dock, the host controller restarted on the same
boot. The same Dell connected directly at two lanes of 20 Gb/s in each
direction with PCIe authorization still withheld. The connection manager
selected DP OUT 10 on the first router. Both adapters reached HBR3 ×4.
This used the temporary lab clock and route setup on build 27. It does
not validate the new kernel interface.

At 5120×2160 and 29.995 Hz the display controller reported four drops
in hotplug detect before the fifth attempt held. The camera saw both halves
of the reversing color pattern and intermittent dark frames. A separate
11-second gray field had zero dark frames and no detected horizontal
lines in 330 camera frames. This short sample cannot rule out brief
lines like those seen with the dock.

At 59.985 Hz with 10-bit RGB and no DSC, the camera briefly saw both
pattern states. On two gray fields, 225 of 329 and 313 of 330 camera
frames were dark. The camera test samples the center of the picture
and counts mean 8-bit luma below 30 during the steady part of the field.
Across 90 one-second samples the ingress counter advanced by about
10.24 million packets/s, with no loss of bonding, PCIe root errors or
DART fault interrupts. No display controller hotplug was logged during
this interval. A dock is therefore unnecessary to reproduce blanking
at native 60 Hz. That does not identify where the stream breaks down.

Temporary GNOME modesets on the same trained link kept 10-bit RGB SDR
without DSC. The receiver timing table listed the chosen color mode
as safe without compression for all tested timings. Lower resolutions
also showed intermittent or sustained darkness.

| Mode | Pixel clock (MHz) | Dark frames / sampled frames | Ingress (M packets/s) |
| --- | ---: | ---: | ---: |
| 3840×2160 at 59.997 Hz | 533.250 | 332 / 332 | 7.78 |
| 2560×1440 at 59.951 Hz | 241.500 | 37 / 332 | 3.63 |
| 5120×2160 at 59.985 Hz, repeat | 703.750 | 297 / 331 | 10.24 |
| 1920×1080 at 59.940 Hz | 148.352 | 6 / 330 | 2.14 |
| 5120×2160 at 29.995 Hz, return | 347.000 | 7 / 330 | 5.25 |

The operator reports intermittent thin horizontal black lines, apparently
one pixel tall, throughout the tests, including the direct connection.
The coarse gray-field test can miss these. A 1080-row camera looking at a
2160-row display can miss a single display row or a brief event.
Treat the line artifacts and longer blackouts as separate observations.

Two longer gray fields at native 30 Hz used a detector that compared
each row across 16 strips with nearby rows and adjacent frames. It
flagged 3 and 8 possible transient lines. Most were near the bottom of
the camera crop. These candidates cannot establish line height
or the event rate. The second run had repeated camera mux timestamps.
The comparison used host arrival times and cannot establish frame-level
synchronization.

AUX counter changes occurred about every 11.5 to 11.8 seconds within
these samples. Neither the candidate lines nor the longer blackouts
consistently coincided with them. All 696 quarter-second intervals in
the observation windows showed advancing ingress counters at roughly
5.25 million packets/s. Such averages cannot exclude short disruptions,
clock drift or a failure after the ingress counter.

## What to isolate next

In a clean-room configuration trace of the docked path, the connection
manager set bit 8 in the DP OUT adapter's ADP_DP_CS_3 before enabling
the adapter. In the direct Linux trial that bit read clear during video.
The observation does not establish what the bit does, whether it persists,
or whether it matters to this failure. The direct router is Thunderbolt 3.
The new lab kernel's first-hop USB4 timing condition does not cover it.

A useful control would change only the pre-enable setting on a fresh
connection. Keep the display, cable, source clock sequence and mode order
fixed. Check the write and readback separately and repeat the baseline
to account for variation between connections. Do not change timing on
a running link or derive a monitor-specific default from this comparison.

## Direct disconnect and measurement checks

On physical unplug the Thunderbolt domain and PCIe root disappeared
and all nine controller and PHY power clients suspended. The display
controller still exposed a connected, enabled output. Lowering HPD
released it. The temporary display settings and authorization policy
were restored without a reboot.

For the next camera comparison, use a microsecond encoder time base
with passthrough pacing. In a synthetic 60-frame sequence with uneven
arrival times, frame-rate rounding caused 29 timestamp warnings. The
finer time base removed all 29 and preserved all 58 frames with both
neighbors available to the line detector. This tests the measurement
tool only. The earlier camera observations retain their timing limits.

## Direct comparison with DP OUT control bit 8 set at startup

On a fresh direct connection, build 27 set ADP_DP_CS_3 bit 8 before
enabling DP OUT. The control read back set before the source was
started and during the stream. The temporary kernel option was back
at its original value before starting the source. The path, link rate,
pixel formats and requested mode sequence matched the direct baseline.

The first 14 native 30 Hz streams terminated. The fifteenth held after
95 seconds, compared with four terminations and 27 seconds on the prior
connection. In all 18 failed starts, the display controller reported
termination 1.003 seconds after the second HDCP session service
appeared, to within 0.2 ms. The next hotplug assertion followed about
5.27 seconds later. This identifies a repeatable place to instrument.
It does not establish why the stream terminated. The ingress counter
briefly reached 5.25 million packets/s during failed attempts and fell
to about 0.10 million packets/s between attempts.

The held native 30 Hz stream showed no pattern reversal. Both native
60 Hz gray fields were dark throughout, 659 camera frames in total.
The ingress counter averaged 10.24 million packets/s across 90 samples.
The camera detected no pattern at 3840×2160, 2560×1440 or 1920×1080
at about 60 Hz. The repeat at native 60 Hz and return to native
30 Hz were also dark. All 2640 camera frames across the eight gray
measurement windows were below the luma threshold. PCIe stayed
unauthorized and the root and DART error counts stayed at zero.

## Display-only reconnect

With native 30 Hz selected and video packets still flowing, the lab
tool lowered display hotplug, waited for the transmitter to acknowledge
zero rate and checked that video traffic had drained. It reasserted
hotplug with the original refresh cap on the same physical connection.
It did not reprogram clocks, toggle synchronization, rewrite adapter
controls or recreate the Thunderbolt tunnel.

The first new stream terminated with the same delay. The next held
and the camera saw both halves of the reversing pattern. The short
gray field had 8 dark frames out of 330. The option alone did not fix
startup. A picture could also return with the bit still set, so the
initial black screen cannot be attributed to that bit alone.

In a longer gray test after recovery the camera saw 80 dark frames out
of 1569, plus six possible line events. The microsecond encoder time
base removed the mux timestamp warnings on this live test. The optical
limits of the camera remain. Events are counted as detector candidates
and cannot establish single-pixel faults.

Re-selecting native 60 Hz still failed the pattern reversal. The
camera measured 215 dark frames out of 329 on the gray field despite
another 40 seconds of continuous video packet counts.
Returning to native 30 Hz restored both visible pattern states.

## Router time observations

The direct first hop reported bidirectional synchronization enabled
at both ends. The host timestamp interval was 1000 and the downstream
interval was 16. Neither router indicated time disruption. Sequential
read-only samples of both local time counters covered 153 seconds.
The raw host-minus-downstream reading had a median of 7.2 ms. Reading
the downstream configuration took a median of 108 ms, compared with
4 ms for the host. The reads were asynchronous and the sample times
within those reads are unknown. These data establish neither a drift
rate nor a causal link to the image failures.

For a separate startup comparison, return the output control to the
baseline and change only the host timestamp interval before the DP
adapters are enabled. Verify both intervals by readback on the isolated
bidirectional path. Avoid restarting synchronization on a live link.

## Direct comparison with the host time packet interval set to zero

On a fresh direct Thunderbolt 3 attachment, build 27 disabled the host
time packet source during tunnel activation, before enabling the DP
adapters. The DP OUT control bit from the previous experiment was clear.
Readback showed host interval 0 and downstream interval 16 with
bidirectional synchronization enabled at both ends. The module option
was restored before preparing the display. There was no live change to
synchronization or the PHY clock.

The first 5120×2160 at 29.995 Hz stream terminated after the same
1.003-second delay seen in the two prior tests. The second attempt
held. The camera did not detect the pattern reversal, and all 332
sampled frames of the gray field were dark. The measured ingress rate
during video was approximately 5.25 million packets/s.

At 59.985 Hz, uncompressed 10-bit RGB, the same path delivered about
10.24 million ingress packets per second for 90 seconds. Both pattern
tests failed. All 662 sampled gray frames were dark. Twenty-five pairs
of sequential clock reads spanned 72 seconds and confirmed the two
intervals. The downstream read took a median of 108 ms. As in the
prior experiment, that limits conclusions about the clock offset.

A display-only hotplug cycle on the retained tunnel kept the 60 Hz
mode available. After a zero transmitter rate acknowledgment and
confirmation that video packets had drained, the source reasserted
hotplug. GNOME selected 29.995 Hz even though it listed 59.985 Hz
as preferred. This time the first stream held and the camera saw
both states of the reversing test pattern.

That recovery was incomplete. Five of 330 gray frames were dark.
Reapplying native 59.985 Hz failed the reversal test and 308 of 330
gray frames were dark. At 3840×2160 and 59.997 Hz all 330 were dark.
At 2560×1440 and 59.951 Hz both pattern states were visible, with
16 of 332 gray frames dark.

Returning to native 29.995 Hz gave zero dark samples in a short
330-frame check. A longer gray field on the same connection caught
391 dark samples among 2,968, including a run lasting about nine
seconds. Four more samples met the threshold for a possible horizontal
line. The camera cannot reliably resolve individual display rows.
Frame counts describe camera samples, not the fraction of time blank.

Across 468 quarter-second windows, ingress stayed between 5.15 and
5.36 million packets/s, including during the long dark interval.
All sampled AUX request and response counters matched. Dark intervals
also began several seconds away from the nearest observed AUX activity.
These counters do not establish delivery or decoding at the sink.
Changing the host time packet source alone did not resolve the fault.

## A separate input buffer check

Read-only inspection of the active path found zero non-flow-controlled
buffers assigned at the host DP IN and twelve at the downstream lane
adapter. The generic Linux credit helper deliberately skips non-lane
adapters on USB4 routers. In three prior clean-room configuration traces
the host programmed five such buffers at DP IN. This is a configuration
difference. It does not demonstrate buffer starvation.

Test the existing lab option on a fresh connection with the original
time packet settings and unchanged DP OUT control. Check the allocation
on both ends before enabling the display. Keep this experiment isolated
from generic credit policy.

## Five non-flow-controlled buffers on DP IN

A fresh direct Thunderbolt 3 connection on build 27 kept the original
host and device time packet intervals of 1000 and 16. The downstream
control bit 8 remained clear. The connection manager programmed five
buffers at DP IN before enabling video. Readback showed 5 of 179 at the
source and 12 of 120 at the downstream lane adapter, both before video
and at native 60 Hz. The bonded link ran at two lanes of 20 Gb/s each
way. PCIe authorization remained off.

The first stream terminated 1.003 seconds after the last authentication
service event. Hotplug returned 5.27 seconds after termination. The
second 5120×2160 at 29.995 Hz stream held, the camera saw the color
pattern reverse and none of 329 gray field samples was dark.

At 59.985 Hz the camera briefly saw both pattern states. In two
11-second gray fields, 197 of 331 and 208 of 330 samples were dark.
All 90 one-second samples showed advancing ingress, averaging 10.24
million packets/s. No controller hotplug occurred during this interval.
Matching the five-buffer allocation alone did not resolve either the
initial retry or the repeated blackouts. Results vary across connections,
so these counts do not establish the magnitude of any improvement.

## Equal pixel clock comparison

On the same HBR3 ×4 tunnel, 1920×1080 at 60 and 50 Hz both use a
148.5 MHz pixel clock and 1125 total rows. The horizontal totals are
2200 and 2640 pixels respectively. Both use 10-bit SDR RGB without DSC.
The active image data rate changes with the frame rate. Each run
sampled a constant gray field for 30 seconds after settling.

| Refresh | Dark samples | Dark runs | Ingress (M packets/s) |
| --- | ---: | ---: | ---: |
| 60 Hz | 6 / 855 | 1 | 2.142 |
| 50 Hz | 55 / 825 | 2 | 1.785 |
| 60 Hz repeat | 66 / 808 | 2 | 2.142 |

The 50 Hz count falls between the two 60 Hz runs. Neither timing
eliminated the fault. The repeats show why one short observation
cannot establish an improvement.

## Native timing repeats

At 5120×2160 and 59.985 Hz, the camera found 699 dark samples out
of 1,135 over 56.8 seconds. Among 23 complete dark runs, median time
between onsets was 2.38 seconds (range 2.32–2.47), and median duration
was 1.59 seconds. Sampled video ingress remained between 10.09 and
10.40 million packets/s. AUX counter changes were far less frequent.

At 29.995 Hz the equivalent observation saw 58 of 1,611 samples dark
in two runs lasting about 1.6 seconds each. Both began more than 52
seconds after camera start. Two additional samples met the possible
line threshold. Ingress stayed between 5.17 and 5.34 million packets/s.
Both runs had matching AUX counters at all 228 sampled intervals.
Camera exposure and delivery times vary, so use host timestamps for
duration estimates. The camera cannot rule out single-row artifacts.

For the next comparison the timing table offers full-range 8-bit and
10-bit RGB at the same native timings without compression. Holding
timing, lane rate and lane count fixed while changing color depth
would separate stream payload from pixel clock more directly.

## RGB depth comparison preparation

The j614c lab kernel booted with the 8-bit override disabled. With
the port empty the route was free and all nine power domain clients
were suspended. This check covers startup only.

An offline harness compiled the color parser and selection code with
AddressSanitizer and UndefinedBehaviorSanitizer. Of 29 nonvirtual
timings in a saved display table, 25 selected a different color ID
with the override. Each change was from 10 to 8 bits per component
with matching RGB encoding, range, colorimetry and transfer function.
The alternate IDs were absent from both the unsafe and compression
required lists. All 25 synthetic cases passed, including missing
lists, out-of-range IDs, reversed key order and an HDR selection.

For the native 703.75 MHz timing, the uncompressed clock × bits per
pixel estimate falls from 21.11 to 16.89 Gb/s. To check whether that
changes the observed blackouts, repeat the same full modeset at 10,
8 and 10 bits on one connection. Verify the selected color, timing
and compression state each time before measuring the screen.

## Direct RGB depth comparison at 59.985 Hz

On lab build 29, the kernel's guarded `dp_prepare` arm and clock
steps each succeeded once on the direct Dell connection. Both link
directions had two 20 Gb/s lanes. DP negotiated HBR3 ×4. The display
controller removed hotplug detect twice at startup. On both attempts
the video interface opened successfully and terminated 1.002–1.003 s
after the last authentication service appeared. The third attempt
held. The timing alone does not establish the cause.

Each run switched from 29.995 Hz to the same 5120×2160 timing with a
703.75 MHz clock and 5280 × 2222 totals. The controller confirmed the
requested full-range SDR RGB depth each time, with DSC and VRR off.
The timing table allowed both color IDs without compression. The
override was enabled only for the middle modeset.

| Bits per component | Dark samples | Estimated seconds dark | Mean video ingress (M packets/s) |
| --- | ---: | ---: | ---: |
| 10 | 769 / 826 | 52.92 | 10.240 |
| 8 | 569 / 937 | 36.08 | 8.297 |
| 10 repeat | 533 / 868 | 34.36 | 10.240 |

The camera observed a constant gray field for 56.8 s per run. To allow
for variable frame delivery, count time below luma 30 using midpoints
between adjacent sample arrivals. These are estimates. Changing the
threshold to 25 or 35 moves the middle result to 22.68 or 41.69 s.
All three runs showed repeated blackouts. At the original threshold,
the two 10-bit results bracket the 8-bit result. Reducing traffic by
19% did not establish a repeatable improvement.

Video ingress advanced in all 684 quarter-second intervals. Each pair
of AUX counters agreed at the sampled endpoints. No display hotplug
or FIFO error appeared during the measurement windows. These checks
can miss short disruptions and cannot establish what reached the panel.
There were too few stable bright frames to assess thin horizontal lines.

## Direct RGB depth comparison at 29.995 Hz

On the same connection, the first 10-bit sample had 13.19 seconds
of darkness. The transition back to 59.985 Hz before testing 8 bits
triggered a hotplug loss while the depth override was still off.
Three more automatic attempts lost hotplug. The fourth held at
29.995 Hz. The host did not prepare the tunnel a second time.

After recovery, a fresh sequence used the same 56.8-second measurement
window and luma threshold as above. Each run began with a 10-bit
59.985 Hz modeset, followed by a switch to 5120×2160 at 29.995 Hz.
The display controller confirmed the same 347 MHz clock, 5280 × 2191
totals, full-range SDR RGB, no compression and no variable refresh.

| Bits per component | Dark samples | Estimated seconds dark | Possible line events | Mean video ingress (M packets/s) |
| --- | ---: | ---: | ---: | ---: |
| 10 | 73 / 1,561 | 3.94 | 1 | 5.250 |
| 8 | 24 / 1,629 | 1.35 | 3 | 4.213 |
| 10 repeat | 78 / 1,503 | 4.23 | 2 | 5.250 |
| 8 repeat | 0 / 1,664 | 0.00 | 1 | 4.213 |
| 10 final | 243 / 1,423 | 14.63 | 1 | 5.250 |

At this timing both 8-bit runs had less estimated time dark than
any of the three 10-bit controls. The first 8-bit run still had two
blackouts. The second stayed lit for the full measurement window.
The detector flagged possible lines in every run. All 1,140
quarter-second intervals showed advancing video ingress counters,
with matching AUX counter pairs. The final reversing color pattern
was visible in both orientations with a brief interruption.

Between the first three samples and the last pair, a separate
10-bit gray field tested whether changes in DP OUT adapter status
track the picture. At five reads per second, only bit 22 of
ADP_DP_CS_3 changed in the steady window. Its five sampled rising edges
were about 11.6 s apart. Only 5 of 16 transitions into or out of
darkness fell within half a second of a sampled change. Neither
possible line event did. These observations do not identify the
function of the bit.

The connection remained bonded at two 20 Gb/s lanes each way.
The PCIe root reported zero AER counts and the DART fault interrupt
count stayed at zero. The 8-bit override was cleared after each
selection. The final control used the default 10-bit choice.

The 30 Hz results justify testing depth again on a fresh connection.
The sample is small, all runs share one physical link, and lowering
depth did not fix the 60 Hz failures. There is no basis here for a
display-specific default. The camera cannot distinguish a one-row
artifact from changes in exposure or sampling.

## Separating live failures from disconnect events

On the direct Dell test, the first logged transmitter FIFO error
followed the router unplug event by 479 ms and the control channel
stop by about 2 ms. All 68 recorded FIFO messages occurred after
unplug, while the lab route was still held. The earlier LG reconnect
also logged a FIFO interrupt on removal. The messages do not explain
the dark intervals measured while the Dell was connected. A future
automatic teardown should promptly drop display hotplug on route loss.

The direct LG test on build 27 used a pixel clock of 849.25 MHz at
10 bits per component without DSC, about 25.48 Gb/s by the clock
estimate. The direct Dell at 703.75 MHz used about 21.11 Gb/s with
the same depth and compression setting. Both negotiated HBR3 ×4.
The LG passed the camera pattern check at the higher rate. This
weakens the case for a single host bandwidth ceiling. The tests used
different router generations, software setups and observation windows.
They cannot isolate a cable, router, transmitter or receiver fault.

## What the existing Dell captures can test

The USB-IF [clock restoration overview](https://www.usb.org/sites/default/files/D2T1-3%20-%20USB4%20Time%20Sync%20-%20Host%20Interface%20-%20CM%20-%20TBT3.pdf#page=15)
explains why packet counts are insufficient. The receiving adapter
needs a time reference to reconstruct the source link clock.
Configuration readback cannot verify clock recovery at the output.

The known-good macOS run 50 used the OWC dock and the Dell.
The display controller reported the same 703.75 MHz, 5280 × 2222
timing, color selection, 10-bit depth and disabled compression as
Linux at native 60 Hz. That narrows the search beyond mode selection.

In the docked configuration traffic from runs 33, 49 and 50, the
connection manager programmed both downstream routers. Their time
packet intervals went from 0 to 16, the frequency measurement window
from 32 to 800 and the four averaging fields from 4 to 8. Only run 50
is used here as the reference for a working picture. Host interval
reads returned 0.

On the fresh direct Linux attachment the Thunderbolt 3 router already
reported bidirectional HiFi at discovery. The lab kernel can skip
reconfiguration when current and requested modes agree. Its Apple
first-hop timing rule applies only to USB4 routers. The direct Dell
read back interval 16, window 800 and all four averages at 8.
The host interval was 1000. An earlier test changing that interval
alone still had blackouts. The docked trace cannot establish the
correct direct startup sequence.

A useful next reference would capture the same direct connection,
starting before attachment and continuing through stable native 60 Hz.
Compare router initialization and adapter enable order, the negotiated
DP capabilities and display-controller timing with a verified picture.
Keep synchronization untouched on a live connection.

## Fresh direct attachment at 29.995 Hz

The test reversed depth order on the same cable. Each sample again
used the 347 MHz native timing after a 10-bit 59.985 Hz transition.
Each gray-field window was 56.8 seconds.

| Bits per component | Dark samples | Estimated seconds dark | Possible line events | Mean video ingress (M packets/s) |
| --- | ---: | ---: | ---: | ---: |
| 8 | 36 / 1,586 | 1.77 | 1 | 4.213 |
| 10 | 37 / 1,595 | 1.82 | 1 | 5.250 |
| 8 repeat | 29 / 1,614 | 1.49 | 1 | 4.213 |

All three runs had blackouts and one possible horizontal line each.
The 10-bit sample was within 0.06 seconds of the first 8-bit sample
despite a 25% increase in packet rate. The larger improvement from
the previous connection did not reproduce. Keep the default depth
selection unchanged.

The controller dropped hotplug twice at startup. A single FIFO
message with zero clocks preceded the first modeset. No such events
appeared during the three steady measurement windows. The ingress
counter advanced in all 684 sampled intervals and each pair of AUX
counters agreed. Both directions remained bonded at two 20 Gb/s
lanes and the DP link remained at HBR3 ×4.

## Direct macOS reference on the same Dell

Run 51 used the same front-left cable and a single Thunderbolt 3
router. The video path went from host DP IN 5 to first-router DP OUT
10. The display controller selected full-range 10-bit RGB at native
60, 30 and 60 Hz with DSC and VRR off. Clock and totals agreed with
the Linux measurements at both timings.

| Gray field | Seconds | Camera samples | Mean luma below 30 |
| --- | ---: | ---: | ---: |
| 59.985 Hz | 66.5 | 1,957 | 0 |
| 29.995 Hz | 69.5 | 2,046 | 0 |
| 59.985 Hz return | 69.5 | 2,044 | 0 |

Recounting the aggregate samples confirmed no dark frames in these
windows. No HPD loss appeared in the display log. The two systems used
different camera crops and auto-exposure. The check cannot exclude
single-row defects. macOS also established a PCIe tunnel, whereas Linux
withheld PCIe authorization during the direct comparison.

### Same final settings, different initialization

The Dell initially reported interval 16, frequency window 800 and
averaging fields of 8. Despite that initial state, macOS reconfigured
the downstream time management unit before activating the video path.
It temporarily changed the interval, synchronization state, window and
averaging parameters. The host interval read zero. Combining the host
time fields and discarding the fractional part yielded exactly the
64-bit value written to the Dell's post-local-time registers.

The next two post-time words were zero. The capture contains write
acknowledgments but no subsequent completion poll of those words.
Clock convergence remains unverified. The Linux
USB4 time-posting helper skips Thunderbolt 3 routers and uses a
different trigger and completion sequence on USB4. The observed
timestamp is specific to the instant of the read. Never replay it.

The direct validation and connection requests also differed from the
docked reference. Both retained the same target. One capture cannot
show which differences are meaningful. Keep the original Linux setup
for the depth comparison and investigate startup separately.

## Fresh direct Linux attachment after run 51

With the original lab settings, the guarded arm and clock steps each
ran once. The display controller asserted hotplug seven times over
40.661 s. The first six interfaces terminated 1.002–1.003 s after the
last authentication service announcement. Each subsequent assertion
arrived 5.27–5.29 s after teardown. The DP tunnel stayed active through
the retries. The repeatable delay warrants checking the interface
lifecycle separately from any loss of video after startup.

Each transition started at native 29.995 Hz. The controller selected
5120 × 2160 at 59.985 Hz with 5280 × 2222 totals and a 703.75 MHz
clock in all three runs. Only RGB depth varied. Range stayed full,
transfer stayed SDR, and DSC and VRR remained disabled.

| RGB bits per component | DCP timing / color IDs | Mean video ingress (M packets/s) |
| --- | --- | ---: |
| 10 | 85 / 95 | 10.240 |
| 8 | 85 / 89 | 8.297 |
| 10 repeat | 85 / 95 | 10.240 |

Ingress advanced in all 684 quarter-second intervals. Sampled AUX
counter pairs agreed. No controller hotplug, FIFO error, AER or DART
fault appeared in the measurement windows. The link remained HBR3 ×4
with two 20 Gb/s lanes in each Thunderbolt direction. The controller
returned to 29.995 Hz at 10 bits per component.

Exclude these three runs from optical comparisons. The camera crop
read zero for every steady gray sample and failed to detect either
orientation of a color pattern at 29.995 Hz afterward. This leaves
picture delivery unresolved. Require a successful optical check before
and after the next comparison.

## Direct display remains dark despite controller recovery

The operator confirmed that the panel was black with native 30 Hz
active after the comparison. This corroborates the final dark check
but cannot establish what happened in every earlier window.

A temporary 1920 × 1080 mode at 60 Hz with 10-bit RGB, 148.5 MHz
pixel clock and no compression also failed the camera pattern check.
Mean video ingress was 2.142 million packets/s. Returning to native
30 Hz did not restore the pattern.

One software hotplug cycle on the held tunnel stopped the stream.
The controller acknowledged a zero rate. Traffic dropped below 250 packets
per 200 ms before hotplug was reasserted. There was no new tunnel
activation or clock setup. Seventeen automatic attempts terminated
1.002–1.004 s after the last authentication service announcement.
The eighteenth assertion held, 115.263 s after the first. Linux
reported native 30 Hz again. The camera still saw black. A successful
modeset or a short interval of active scanout is insufficient as an
end-to-end recovery test.

### Interrupt delivery and receiver status

The working direct macOS trace contains three group 8 command 9
notifications to the display controller. The first followed the first
mode configuration log by 1.660 s. The other two followed the timing
selection logs by 15 and 14 ms, before mode configuration completed.
The direct trace does not identify the interrupt source. These offsets
are observations and should not be used as timers.

On Linux one diagnostic software notification on the settled dark
stream returned success. No change in the sampled AUX counters appeared
until about 3.3 s later. Video ingress averaged 5.249 million packets/s
across 96 quarter-second intervals. The camera remained dark. This
late notification cannot test timely handling of a real receiver event.

For the next trace, distinguish a change in hotplug level from a short
interrupt. Correlate real interrupts with controller notifications
and existing receiver status reports. Check lane lock and alignment
separately from downstream stream synchronization. Neither the
available logs nor packet counts establish the sink's sync state.
Keep a physical reconnect available when software recovery fails.

## Direct comparison with optical controls after a physical reconnect

The Dell came up on the first hotplug assertion. A transmitter FIFO
message with both clocks at zero appeared about 2 ms after the software
hotplug request, more than five seconds before the first firmware
mode configuration. There were no FIFO or hotplug events during the
three gray fields. The camera detected both orientations of a reversing
color pattern at native 30 Hz before and after the comparison.

Each 59.985 Hz selection started from native 29.995 Hz. Firmware
confirmed 5120 × 2160, a 703.75 MHz pixel clock, 5280 × 2222 totals,
full-range SDR RGB, no DSC and no VRR. The timing ID remained 85.
The color IDs were 95, 89 and 95. Only the middle selection used
the temporary 8-bit override.

| Bits per component | Dark samples | Seconds dark out of 56.8 | Mean ingress (M packets/s) |
| --- | ---: | ---: | ---: |
| 10 | 476 / 875 | 29.955 | 10.240 |
| 8 | 686 / 997 | 40.310 | 8.297 |
| 10 repeat | 820 / 869 | 54.155 | 10.240 |

Use the time estimates because camera sampling varied with brightness.
The estimates use midpoints between samples. Changing the luma threshold
from 30 to 25 or 35 shifted each estimate by less than 0.1 s. As in
the first usable native 60 Hz trial, the two 10-bit results bracket
the 8-bit result. The 19% reduction in video traffic did not produce
a repeatable improvement.

All 684 quarter-second intervals had advancing video ingress and
matching AUX counter pairs. In the first 10-bit run, the median rate
was 10.240 million packets/s during both dark and lit intervals. At
8 bits the corresponding rates were 8.297 and 8.298 million packets/s.
For this check, classify an interval only when all camera samples
within it and 100 ms on either side were below 25 or above 60, with
at least five samples. Only two intervals in the final run qualified
as lit. The ingress counts cannot establish delivery at the panel.

### Follow-up at native 29.995 Hz

On the same link the next 56.8 s window had zero dark samples among
829 and a mean ingress rate of 5.250 million packets/s. This measures
brightness only. Although the reversal immediately after the RGB series
succeeded, three later pattern checks failed to show a reversal. On
the third check the external DRM plane changed framebuffer at pattern
onset, reversal and exit, while the camera color samples stayed similar.
Framebuffer changes do not prove the panel updated. Exclude this
follow-up from claims of stable moving video.

The operator subsequently confirmed a live desktop at 29.995 Hz with
occasional loss and return of the picture. The unchanging camera colors
cannot establish a persistent freeze or measure the dropout rate.
The two successful optical controls immediately bracketing the 60 Hz
series are separate from these later checks.

## DP input interrupts on the lab board

The board description assigns ATC1 DP inputs 0 and 1 interrupt
numbers 1834 and 1835. Neither appears in the running lab device
tree's SoC interrupt properties. The NHI has interrupts 1810–1833
for its ring pairs. The lab clock helper examines input events during
setup, but that does not service subsequent receiver interrupts.

Do not append these two interrupts to the NHI ring list.
`apple_nhi_probe_irqs()` divides the total interrupt count by two
and looks up matching RX and TX ring names. Two extra entries would
create a fictitious thirteenth pair. Describe DP input resources
separately and map the active input to its display controller.

The working docked trace showed two writes of bit 1 to the input
event register about 30 ms apart. The host sent group 8 command 9
to the controller 9 ms after the second write. A reply followed
5 ms later. The direct trace captured three calls, respectively
2,128, 15 and 14 ms after the corresponding timing selection messages.
It did not capture the input registers. These traces establish an
ordering in one configuration. The cause of blackouts remains open.

An initial kernel test should count real input interrupts while
the route is active and powered. Correlate those counts with mode
changes, sink status and camera transitions. Keep any notification
work out of hard interrupt context, and cancel pending work before
power loss or route reuse. Avoid scheduling notifications by delay.

## First interrupt delivery on the front-left input

The one-shot [DP input observer](tools/dpin-watch/) received an
interrupt on input 0 (AIC 1834) on a fresh direct Dell connection.
The kernel arm and clock steps each ran once. No DP register access
or controller notification was added by the observer.

| Event | ms since arming |
| --- | ---: |
| Software HPD request, just before the call | 58.89 |
| First interrupt handler timestamp | 4,650.76 |
| First DCP hotplug assertion log | 4,678.62 |
| First firmware mode configuration log | 5,090.94 |
| Seventh firmware mode configuration log | 45,763.01 |

The handler ran about 28 ms before the hotplug assertion log and
440 ms before the first mode configuration log. These are host-side
timestamps. Firmware logging and message transport can introduce
latency. The experiment confirms delivery on this line. It cannot
distinguish a change in HPD level from an interrupt requesting a
status check, or tell whether more events followed. Do not translate
every delivery to group 8 command 9.

The controller terminated the first six attempts 1.002–1.003 s after
the last authentication service announcement in each attempt. All seven
selected native 29.995 Hz, 10-bit full-range RGB without DSC or VRR.
One zero-clock FIFO message preceded the first interrupt.

The seventh attempt remained enabled. Two camera checks saw black
through both pattern orientations. During a 17 s sample encompassing
the second check, video ingress advanced in all 85 intervals and
averaged 5.250 million packets/s. The link stayed at HBR3 ×4 on two
20 Gb/s lanes in each direction. PCIe AER counts and the DART fault
interrupt count remained zero.

The module unloaded and the temporary mapping and handler were gone.
The out-of-tree taint remained as expected. The next experiment needs
to identify the pending event at its source on a powered route before
choosing an acknowledgment or forwarding policy.

## Guarded event sampling on the lab kernel

The operator confirmed the black screen during the direct input
interrupt trial. Disconnect shut down the tunnel and controller cleanly.

Build 30 adds the root-readable `dp_events` attribute beside
`dp_prepare` on the opt-in lab controller. It reports a decimal mask
from 0 through 3. Keep bit 0 and bit 1 distinct. Their relationship
to hotplug level and receiver interrupts needs hardware evidence.

The read takes the domain lock and follows the connection manager's
active route. It checks the adapter enables, video path, negotiated
rate, power domains and clock. A busy lock means a missed observation.
An unsupported event bit, invalid clock or changed route invalidates
the sample. No sample acknowledges an event or changes the link.

Sample after clock preparation, after routing, immediately before
software HPD and during startup. Compare each change with the
controller log. The sample time is an interval around the read.
A bit already set at baseline cannot date a subsequent event.
An unchanged bit can hide repeated assertions. This experiment
does not require loading the separate first-interrupt observer.

Offline tests exercised the C paths with simulated bus and input
state. All 48 read cases passed on both source trees, including
HBR2 and HBR3, incomplete negotiation, missing route, disabled
adapters, read errors, stale clocks and unknown event bits. The
simulated reads issued no writes. The original arm, clock and
rearm controls passed separate checks.

## Pending DP input bits during a direct HBR3 startup loop

On one direct Dell connection with build 30, the kernel prepared the
input once. Userspace requested HPD once. The guarded reader returned
zero after clock preparation, after routing and immediately before
that request. Only bit 1 appeared in subsequent nonzero samples.

| Observation | ms relative to the software HPD request |
| --- | ---: |
| Start of last read returning 0 | 4,551.015 |
| End of first read returning 2 | 4,601.257 |
| First DCP hotplug assertion log | 4,617.211 |
| First DCP mode configuration log | 4,960.886 |

The transition preceded the first assertion log by approximately
16–66 ms. The earlier interrupt measurement on a separate connection
falls in this interval. Timing alone cannot identify the interrupt
source. Firmware logging adds latency. No interrupt observer ran here,
and no events were acknowledged or forwarded after initial arming.
Arming writes back pending bits before software HPD. A persistent
bit cannot count repeat assertions or distinguish a level change from
a request to read sink status.

Across 423 reads, 95 returned zero and the remaining 328 returned
2. The last sample came 173.65 s after the request. This window
included 25 DCP hotplug assertions and 25 interface terminations.
Each attempt selected 5120 × 2160 at 29.995 Hz, full-range 10-bit
RGB without DSC or VRR. The interface terminated 1.002–1.004 s
after the last authentication service announcement in each attempt.
The next assertion followed termination by 5.27–5.29 s.

The same two service announcements, clock lookup warning and PMU
read error also occurred on an earlier direct connection that passed
the optical pattern check. Their presence alone does not explain
the startup loop.

In a 27 s sample, median video ingress was 5.248 million packets/s
between consecutive connected readings and 0.099 million between
consecutive disconnected readings. The direct USB4 link stayed at
two 20 Gb/s lanes each way. The sampled PCIe AER counts and DART
fault interrupt count stayed zero.

The initial three-minute check timed out without a stable stream.
DCP terminated 31 attempts, each 1.002–1.004 s after the last
authentication service announcement. Attempt 32 held, 210.324 s
after the first assertion. All 32 selected the same timing and color
mode. There was no second software HPD request or input preparation.

On the same physical connection, the camera then detected both
orientations of the color pattern at native 29.995 Hz. Video ingress
advanced in all 85 intervals across 17 s and averaged 5.250 million
packets/s. All ten guarded reads during the optical check returned
2. There was a sampling gap spanning recovery, so the mask at the
instant of recovery is unknown.

A pending value of 2 is compatible with visible video. Its presence
alone cannot explain the repeated teardown. The next comparison
should isolate what differs in the first second after service
announcement on failed and sustained attempts. A short optical
check cannot establish long-term stability.

## What a live dropout rules out

After the successful pattern reversal on build 30, the operator
reported continued picture loss and return, plus thin horizontal
lines. The controller still reported the original mode. Treat
startup retries, live dropouts and row defects as separate outcomes.
A single successful reversal establishes only brief picture delivery.

To check whether a full dropout requires an AUX transaction or a
sustained interruption in packet delivery, revisit the three direct
59.985 Hz gray fields with optical controls on build 29. Use the
same 56.8 s windows. Require camera luma above 60 at both ends and
at least 0.5 s continuously sampled below 25 between them. Discard
mixed runs. Extend each interval by 250 ms on both sides and round
outward to the surrounding counter samples.

| RGB depth | Qualifying dark episodes | No change in any of the four AUX counters |
| --- | ---: | ---: |
| 10 | 10 | 5 |
| 8 | 16 | 11 |
| 10 repeat | 3 | 1 |

In the first field, 58 consecutive dark samples spanned 3.55 s.
All 18 enclosing video counter intervals at the downstream router
measured 10.234–10.249 million packets/s. None of the sampled AUX
counters changed, including through return of the picture. The
controller logged no HPD loss during these fields.

This rules out a seconds-long stoppage of arriving video packets
as a requirement for darkness. It also shows that some recoveries
need no change in the observed tunneled AUX counters. It cannot
verify pixel contents, exclude brief disruptions, or show whether
the output adapter reconstructed a stream the receiver could use.
The lab driver's swap completion path reports a constant zero for
the DRM frame CRC, so this value cannot verify the source pixels.

The next useful measurement is receiver synchronization during a
confirmed dropout, with a lit reference on the same link. Compare
lane lock and alignment with stream synchronization. Record unknown
when the receiver provides no observation. Avoid inferring either
from packet counts or a pending input bit.

## Live brightness and traffic on build 30 after the startup loop

The owner reported another dropout and recovery. A subsequent passive
three-minute observation used the unchanged direct path at native
29.995 Hz, 10-bit RGB, HBR3 ×4. The connection stayed up. No new
modeset, hotplug or controller fault appeared in the filtered journal.
The observation did not change the mode, show a pattern, rearm an
input or acknowledge or forward an event.

The camera saw eight dark intervals bracketed by light. Six spanned
1.417–1.528 s between the first and last dark arrivals. All eight
had advancing video ingress at the downstream router. Seven had no
change in the one observed downstream AUX counter. The framebuffer
ID on the external plane did not change across 925 route samples.
All 185 guarded input samples returned 2.

| Start (s) | Dark span (s) | Dark samples | Counter intervals | Ingress range (M packets/s) | AUX delta |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 28.469 | 0.244 | 6 | 6 | 5.242–5.258 | 0 |
| 66.089 | 1.436 | 43 | 11 | 5.246–5.253 | 0 |
| 108.734 | 1.486 | 44 | 12 | 5.243–5.258 | 0 |
| 122.725 | 1.507 | 45 | 11 | 5.245–5.254 | 0 |
| 125.49 | 1.417 | 42 | 12 | 5.245–5.254 | 0 |
| 137.931 | 0.162 | 4 | 5 | 5.229–5.271 | 0 |
| 147.437 | 1.507 | 45 | 12 | 5.245–5.254 | 0 |
| 152.847 | 1.528 | 45 | 12 | 5.246–5.254 | 2 |

Times start at first camera delivery. Excluding the first two seconds
left 5,305 brightness samples. The largest gap was 89 ms. Camera
processing reduced each frame to 9 × 5 grayscale and retained only the
minimum, mean and maximum across the central 7 × 3 cells. No images
were saved. Require at least three arrivals with maximum below 30 and
a maximum above 60 within one second on either side. Thresholds 20,
25, 35 and 40 gave the same count of eight, including six over a second.

The [offline analysis](tools/review-live.py) pairs those light samples
with the enclosing link samples, padding each side by at least 250 ms.
Use the midpoint of each counter read on the host monotonic clock and
unsigned 32-bit differences. The link sampling target was 5 Hz. Input
events were read once per second. The route sampling window extended
slightly beyond camera delivery.

Camera latency, exposure and desktop content are uncontrolled. A dark
sample is an optical observation. It cannot identify what the source
sent. Unchanged framebuffer IDs cannot exclude writes to the same
buffer, brief transitions or a failure in scanout. Averages cannot
show transient packet loss. This test provides no direct measurement
of receiver lock and cannot resolve one-row defects. The time spans
are observations to explain, not a basis for setting a driver timer.

## Independent review follow-up

### Callback coverage and test controls

The original Linux script restored three module parameters at the
first connected and enabled sample, roughly five seconds after the
software hotplug request. The first interface terminated later. The
script had already disabled compact tracing and removed the overrides
for maximum link rate and HPD support. The remaining 31 attempts
lack the same callback coverage. Do not assume that the same reply
was sent throughout. The initial arm also writes back pending bits
before software HPD. The reader itself never clears bits.

The direct macOS reference has 14 group 0 command 7 replies, all
returning 0x82. The first four captured on Linux build 30 also
returned 0x82. Linux then logged a second configuration sequence
after the first group 1 command 4. Both captured Linux link-rate
requests selected 0x1e. The direct reference has one such rate request.
These commands describe different operations. An advertised limit
cannot verify the clock during a later training attempt.

The lab bypass updates software state while skipping physical changes
in the callbacks. Check whether a later request needs the tunnel
equivalent of the omitted operation. The separate Gravity lookup
handles two outputs, but the hardware glue still assumes a particular
host input. HopID 9 is an endpoint value used by the Linux DP path
allocator at both ends. Its presence alone does not prove a collision
between different ports.

### Timing across runs

Using the original steady windows, find contiguous periods at or
above luma 30. Bound transitions by the midpoint between consecutive
camera arrivals and exclude partial periods at the window edges.

| Direct native 59.985 Hz sample | Complete lit periods | Minimum / median / maximum seconds |
| --- | ---: | --- |
| Earlier five-buffer experiment, 10-bit | 23 | 0.722 / 0.817 / 0.898 |
| Later optical series, 10-bit | 10 | 0.274 / 0.423 / 10.767 |
| Same series, 8-bit | 16 | 0.441 / 0.594 / 3.868 |
| Same series, 10-bit repeat | 7 | 0.064 / 0.445 / 0.586 |

The tight cadence in one run does not generalize across runs. The
connections and buffer configurations differed. Several other short
mode windows yielded at most one complete lit interval. These data
cannot distinguish a clock slip from a transient link or source
fault. Even perfectly steady counter deltas over 200 ms cannot set
a millisecond stall bound without a model of buffering and catch-up.

### Short blackout coverage

A separate 100 s observation on the held build 30 desktop used BRIO
720p MJPEG at a requested 60 fps. Variable frame rate was disabled
temporarily and restored. Unlike the earlier desktop capture, each
frame carried a V4L2 buffer sequence and monotonic timestamp. After
two seconds of warmup, 5,674 buffers arrived at 57.9 fps with no
sequence gaps. Two failed JPEG decoding and were excluded. The
maximum gap between valid timestamps was 36 ms and the 99th percentile
was 20 ms. No images were kept.

One interval had 89 consecutive dark observations over 1.520 s.
All central 7 × 3 cells of a 9 × 5 grayscale reduction were below
30. This is a different capture from the eight intervals above.
There was no simultaneous packet capture for this one. The test
cannot establish the cause of a blackout or reliably capture a
one-row artifact. A brief flash can occur between valid frames.

### Next control

Keep the two capability answers constant across retries on a fresh
direct attachment. Bound the duration of diagnostic logging because
it includes raw callback payloads and can perturb timing. Compare
the actual command 7 replies, requested rates, lane transitions and
AUX activity across the failed and sustained attempts. Separate this
test from the proposed rate comparison. No input event acknowledgment
after arming, interrupt forwarding or live time changes are needed.

## Fresh direct connection with the capability overrides held

On the same build 30 boot, physical disconnect removed the router and
stopped its control channel. The DRM connector still reported enabled
until software released the old route. All nine power clients suspended.
The next direct attachment held on the first hotplug assertion. The
camera saw both orientations of the test pattern. The first mode again
used native 5120 × 2160 at 29.995 Hz, full-range 10-bit RGB, DSC and
VRR off. The direct path remained HBR3 ×4. One zero-clock FIFO message
appeared about 2 ms after the software request, before the first
assertion, with no repeat during the observation.

The maximum-rate and HPD-support parameters stayed at 0x82 and 1.
Compact tracing still stopped at the first connected sample because
the trial returned early. The captured window included two 0x82 replies
and one 0x1e rate request. No claim about later replies is possible.
No startup retry occurred, so this connection cannot provide a paired
failed and sustained trace. The corrected offline harness waits for
15 s of continuous enablement, bounded by a six-minute observation
window. Simulations covered immediate success, retries, late success,
timeout and route loss and reproduced the early return in the old code.

### Blackouts with a clear input mask

All 278 reads across startup and initial follow-up returned zero.
The previous attachment showed 2 after its first transition. Initial
arming writes back pending bits on both attachments. Neither trial
acknowledged or forwarded events after arming.

During a separate 150 s camera observation, all 780 concurrent
input reads (about 5 Hz) also returned zero. The camera delivered
58.1 fps after warmup, with five undecodable frames and a 36 ms
maximum gap between usable timestamps. Two short dark spans of
120 and 112 ms occurred on the desktop.

A uniform gray field was shown for 60 s without changing the mode.
Excluding 3.2 s at entry and 1 s at exit left 3,251 usable frames.
The camera saw three complete dark spans inside that window.

| Span (ms) | Consecutive dark frames | Input samples inside span | Video ingress (M packets/s) |
| ---: | ---: | ---: | ---: |
| 104 | 7 | 0 | 5.242–5.259 |
| 84 | 6 | 0 | 5.244–5.258 |
| 3,604 | 211 | 18 | 5.241–5.259 |

For each span every central cell had luma below 30. Packet ranges
cover the surrounding lit samples with 250 ms padding on each side.
The sampled downstream AUX counter did not change across any of
these three windows. During the longest one the sampled external
framebuffer ID was constant and 199 camera frames had central peak
luma zero. The mode and logical hotplug state held. The two shorter
spans fell between input reads.

A continuously pending bit is unnecessary for this symptom. Keeping
the advertised parameters fixed did not prevent it. These observations
cannot exclude short interrupts, corrupt source pixels, clock recovery
problems or a receiver losing sync. One attachment starting on the
first attempt does not establish a startup improvement.

## Measuring relative router time on the same direct path

The host and downstream router local time counters changed relative to
each other during active video. Treat this as a testable synchronization
lead. The observations do not show that the reconstructed DP clock is
wrong or that the router time difference caused a blackout.

### How to reduce the timing uncertainty

The old measurement timed a complete debugfs router read. In this
experiment the downstream read typically took about 110 ms, while
the particular configuration transaction containing the clock took
about 76 microseconds.

Each observation reads the host, then the downstream router, then
the host again. Use the existing Thunderbolt control-channel transmit
and receive tracepoints with a common monotonic clock. Match the
router, TMU capability offset, 26-word length and sequence. Require
a non-dropped reply and match the TMU header and three time words
to the values returned to the reader. Reject ambiguous transactions.
The transaction timestamps are widened by one microsecond on both
ends for trace output rounding. No time posting or other clock writes
are involved.

Decode the integer nanoseconds using the same bit fields as
`tb_switch_tmu_post_time()`. Interpolate host time at the peer read
using the bracketing host observations. Subtract peer time. For the
lower bound, place both host samples at their latest possible times
and the peer sample at its earliest. Reverse those choices for the
upper bound. This assumes that each local counter is sampled within
the matching transaction and that host time is locally linear within
each triplet. It does not require a fixed delay to the peer.

### Result

Two batches of 25 and 52 accepted observations spanned 247.589 s.
One ambiguous transaction after the first batch was discarded. A
larger private trace buffer was used for the second batch. The
median complete downstream read took 109.695 ms. The median time
bracket for the downstream clock transaction was 76 microseconds.
For the host reads it was 287 and 294 microseconds respectively.

| Quantity | Result |
| --- | ---: |
| Host minus peer, first midpoint estimate | 89.273 ms |
| Host minus peer, last midpoint estimate | 88.685 ms |
| Peer gain over the host, midpoint estimate | 588 µs |
| Peer gain using earliest and latest allowed sample times | 209–967 µs |
| Median pairwise slope, peer relative to host | +2.378 ppm |
| Constant slope compatible with all brackets | +0.885 to +3.856 ppm |

No constant offset fits all the brackets. For the slope range,
intersect the allowed slopes for every pair of observations using
the transaction midpoints as the time coordinate. This is a timing
bound under the model above, not a statistical confidence interval.
The [offline calculation](tools/router-clock-bounds.py) uses host
minus peer, so positive peer gain appears as a negative slope.

The two batches separately gave midpoint estimates of +2.422 and
+2.373 ppm. Excluding one unusually long host transaction changed
the overall estimate to +2.377 ppm. As a cross-check, compare
elapsed router counter time divided by elapsed monotonic time over
the first and last observations. Using only the leading host reads
gave +2.364 ppm, and using only the trailing host reads gave +2.380
ppm for peer gain.

The camera overlapped part of the observation and saw three dark
intervals of 136, 3,620 and 1,536 ms on the desktop. Only the two
longer intervals contained a peer clock sample. Three-second spacing
and a gap between batches preclude a reliable onset correlation.
There was no independent receiver lock measurement.

The host interval field was 1000 and the downstream interval was 16.
No sampled router marked time disruption. The direct macOS reference
includes a downstream time initialization sequence but lacks a series
of comparable timestamps during sustained video. A useful control is
to measure a known-good route with the same method and compare its
relative drift. Distinguish local counter behavior from output pixel
timing. Do not restart synchronization on a live route.

## End of the direct trial and next comparison

After physical removal, the control channel stopped about 479 ms
after the router unplug log. The display controller still reported
an enabled connector until the lab route was released. The internal
display stayed active. The test restored the original capability
answers, PHY bypass setting, trace setting and authorization service
state. All nine checked controller and PHY power clients suspended.

For the next comparison, independently verify the picture on another
direct display. Use the same host input, rate and lane count where
supported. Record the actual adapter, router generation, timing and
time configuration. Use a gray field and an optical pattern reversal
alongside at least four minutes of bracketed clock reads. If similar
drift accompanies stable video, drift alone cannot explain the Dell
failures. A difference would still leave router and display differences
as confounding factors.

## Direct replay with synchronized optical and transport observations

Another physical attachment on build 30 used the same direct Dell
route with both capability overrides held. The corrected trace stayed
on through 15 seconds of continuous DRM enablement. The filtered log
contains 18 callback requests and 18 replies. All four command 7 replies
advertised 0x82. The rate request was 0x1e and the lane sequence was
0 then 4. One FIFO report with both clocks zero occurred 2 ms after
the hotplug request, before the first display assertion. The first
assertion held, so no failed attempt was available for comparison.

The output again used HBR3 ×4 and 5120 × 2160 at 29.995 Hz with
full-range 10-bit RGB, DSC off and VRR off. Compact callback tracing
ended before the timed gray-field measurement. The camera ran from
before setup through the gray field. Frame times, input reads, ingress
counters and router transactions share the host monotonic time base.
No image data was retained. No live time adjustments or input event
acknowledgments were made after arming.

The stop signal interrupted a camera poll after the final measurement.
The last buffer was 4.32 s after the final counter sample and 0.14 s
after the gray field ended. The camera restored its mode, frame interval
and automatic frame rate control.

### Optical and ingress results

Exclude the first 3.2 s and last second of the gray field and intersect
with the counter recording. Count consecutive usable frames with all
21 central cells below luma 30 and a peak above 60 on both sides
within half a second. Durations span the first to last dark timestamps.
They omit the unobserved part between frames. A single dark frame
would have zero measured duration.

Over 282.6 s, the camera provided 16,468 frames without a sequence gap.
Five did not decode. The largest gap between usable timestamps
was 36.0 ms. There were 20 complete dark runs ranging from
84 to 3,612 ms. The measured spans totaled 21.33 s. Of these,
11 lasted at least one second.

| Counter interval | Count | Median video (M packets/s) | AUX changes |
| --- | ---: | ---: | ---: |
| Contains first dark frame | 20 | 5.24983 | 1 |
| Contains last only | 15 | 5.24979 | 1 |
| Entirely dark | 92 | 5.24973 | 1 |
| Entirely lit | 1286 | 5.24972 | 22 |

Counter intervals were about 200 ms. The AUX column counts intervals
with an increment. All 1,425 guarded DP input samples returned zero,
including 107 within observed dark spans. The sampled framebuffer
ID changed twice during the counter recording. The sampling cadence
cannot rule out a stall followed by catch-up between reads.

At 226.4 s after requesting the gray field the lit baseline changed.
The median central peak was 144 in the previous two seconds and 90
in a two-second window starting one second later. The cause of that
change is unknown. The first 19 dark runs, totaling 21.23 s, preceded
it. Treat subsequent brightness classifications with caution.

The 3.612 s run had 18 input reads. The first and last ingress samples
inside it were 3.4 s apart. The average video ingress rate across them
was 5.24971 million packets/s. The AUX count and sampled framebuffer
ID did not change between those reads.

### Clock read latency and apparent phase changes

The host, peer, host triplets used the same transaction bounds as
before, now targeting one triplet per second. This places clock reads
and counter reads in sequence, so they do not compete with each other.
The peer time value at the first read was about 35 s on this connection
and 322 s in the earlier series. The observation windows cover different
parts of link operation. Match time since attachment in future controls.

For each pair of successive triplets, subtract the overall fitted
linear change from the change in estimated host minus peer offset.
Classify the interval by whether it contains the first dark frame.
A lit reference interval must avoid every observed dark run and be
inside the gray-field analysis window. This comparison uses the
camera timestamp without assuming a known display pipeline delay.

The 285 accepted triplets span 284.0 s. The median pairwise estimate
of peer gain was 4.238 ppm. Constant gains from 3.026 to
5.581 ppm fit all transaction brackets. The midpoint estimates
for the first and last 30 triplets were 5.43 and
3.55 ppm. The earlier connection gave +2.38 ppm later in its run.
These rates describe local counters. DP clock recovery remains unmeasured.

| Assumed sample instant | Interval | Count | Median absolute change (µs) | Maximum (µs) |
| --- | --- | ---: | ---: | ---: |
| Transaction midpoint | Onset | 20 | 3.20 | 733.82 |
| Transaction midpoint | Lit | 242 | 3.76 | 762.38 |
| Request sent | Onset | 20 | 0.85 | 1.65 |
| Request sent | Lit | 242 | 0.67 | 8.01 |

Read latency matters. For example, a leading host transaction starting
152 ms after one optical onset took 2,211 µs. Its local counter advanced
within 5 µs of the elapsed time between request timestamps. Using the
midpoints of the same transactions instead gave a discrepancy of
about 967 µs for that host counter alone. A long trailing host read
also occurred during lit video. Request timestamps provide a sensitivity
check only. The hardware sampling instant inside a transaction is unknown.

These data do not establish a recurring router time step at blackout
onset. A one-second cadence cannot exclude brief excursions or measure
the reconstructed pixel clock. The downstream ingress counter cannot
show pixel integrity, output lane lock or receiver synchronization.
Compare against stable output with matched timing where available.
For the next same-display experiment prioritize an independent stream
or receiver status observation over further changes to capability
answers.

## Direct USB4 control, first attempt on build 30

After resume the front-left controller opened a DP tunnel from
input 5 to output 13 on the LG. The link had two 20 Gb/s lanes in
each direction. Both DP adapters were enabled. The input advertised
HBR3 ×4 for the remote adapter. PCIe authorization remained off.

The software hotplug request came 286.56 seconds after tunnel
activation. The kernel prepared the clock from the advertised
capability before the receiver negotiation finished.

| Time from request | Observation |
| ---: | --- |
| 1 ms | One FIFO interrupt before any mode was selected |
| 34 ms | Receiver capability read completed, 17,280 Mb/s downstream reported |
| About 50 ms | The guarded input-event read returned ENOLINK |
| 2.178 s | The router reported DP OUT unavailable and the manager stopped the tunnel |
| 4.937 s | The manager activated a new DP tunnel on the same router |

The 17,280 Mb/s result is consistent with HBR2 ×4. The guarded reader
can reject a completed negotiation whose rate or lane count differs
from the advertised limit. It also checks tunnel ownership and active
adapters. ENOLINK alone cannot identify which check failed. The trace
stopped at that refusal, before a link-rate callback could be verified.
No mode was selected. This is a setup failure, distinct from the
Dell blackouts during sustained video.

The rebuilt tunnel had zero video packets across three observations
and one subsequent guarded event read returned 1. The experiment did
not acknowledge or forward that event. The USB4 router remained present
with no AER or DART counts. No time synchronization restart was made.
All 55 bracketed clock observations were on an idle path. Exclude them
from comparisons of active video. Future attempts should distinguish
advertised capability, negotiated bandwidth and the requested PHY
clock, and record the delay between tunnel activation and hotplug.

## Direct USB4 replay after a fresh attach on build 30

Hotplug was requested 7.33 s after the manager activated the display
tunnel, compared with 286.56 s on the preceding attachment. The output
adapter now reported a different initial status. The new attempt reached
25,920 Mb/s (HBR3 ×4) in 49 ms and DCP selected 5120 × 2160 at
30.000 Hz, full-range 10-bit SDR RGB. Changing the time from plug to
request did not isolate a cause. The cable cycle also reset the path.

### A connected desktop can have no working scanout

The first mode completed. The video interface terminated 1.002 s after
the second authentication service announcement. Firmware asserted
hotplug again 2.226 s after termination, but no new mode completed.
The input reader returned 0 on 34 reads, 2 on eight reads and busy once
during setup. These reads ended before the first termination.

The downstream video counter fell from about 5.19 million packets/s
to about 99,350 packets/s. The initial test accepted 15 s of connected
and enabled DRM state during this low-traffic interval. A flip timeout
followed. The output adapter disappeared 34.06 s after the request and
the manager rebuilt the tunnel. The router stayed attached. After the
rebuild, the video counter stayed at zero and a later guarded input
read returned 3. No input event was cleared or forwarded after arming.

The camera saw neither order of the color bars. A temporary desktop
disable encountered flip and commit timeouts. A later desktop enable
accepted the same mode and receiver negotiation again reported 25,920
Mb/s. The controller then reported prepareLink failure, followed by a
second output adapter disappearance. The camera stayed dark. There is
no verified stable LG picture in this run. Neither the bandwidth reading
nor the earlier connected flag is sufficient to accept a comparison.

### Startup across archived sessions

The [offline parser](tools/dp-startup.py) uses one ordered kernel log
per boot, scoped to the same external controller. The following counts
come from 18 boot logs. Attempts on one connection are correlated.
These counts describe the recorded attempts.

Use the first selected mode that completes with link up within two
seconds of a firmware hotplug assertion. For the callback comparison,
require a nonzero rate request in the preceding 400 ms and one group 1
command 4 reply between selection and completion. Count an additional
nonzero group 0 command 9 request after that reply and before completion.
A partial trace lacks at least one prerequisite.

| Observed sequence | Early termination | Session survived five seconds |
| --- | ---: | ---: |
| Additional rate request | 34 | 0 |
| No additional request seen | 0 | 47 |
| Partial callback coverage | 84 | 15 |

Early termination means 950–1,050 ms after the second authentication
service appeared, with both announcements in the first 500 ms after
the mode completed. Survival means no observed termination or loss
boundary for five seconds. It does not imply a working picture. The
command 4 response field at byte 16 was zero in all 81 paired cases.
The extra request could be a response to an earlier failure.

The selection-to-completion interval in the paired cases was 284–294 ms
with an extra request and 209–214 ms without one. In the partial traces,
all 84 early terminations took over 250 ms, but **eight of the 15 surviving
sessions also took over 250 ms**. Do not gate recovery on elapsed time
alone. The startup association says nothing about later intermittent
blackouts or line defects.

For new trials, run the parser with `--require-mode` on the current
attachment log before the optical test. It requires a mode on the
current hotplug assertion and rejects a subsequent tunnel rebuild,
flip timeout or loss of the output. Check live traffic and confirm a
changing pattern on camera separately. Offline replay tests are in
[test-startup.py](tools/test-startup.py).

### Read traffic while the display was idle

The rebuilt tunnel was waiting indefinitely for receiver negotiation.
A ten-second trace of existing host configuration read requests contained
15,684 reads, all to the same DP IN common capability register. The trace
reported no overwritten entries. Splitting at gaps above 10 ms and
excluding the edge batches gave 129 complete bursts. The median burst
contained 120 reads spanning 24.92 ms, with a 51.10 ms median gap.
The worker holds the domain mutex across the read loop and its sleeps.
The spans measure elapsed time. CPU usage was not measured.

[Gravity experiment 54cba40166](https://github.com/point-source/linux/commit/54cba40166d577ce8cbbc1d0dc2e0d34d4c4723a)
keeps finite deadlines and the first 12 s of indefinite waits. After
that it performs one read per delayed work invocation. It continues
retrying. The same zero-timeout helper now returns immediately after
an unsuccessful single check during bandwidth accounting.

The arm64 built-in and module configurations built. All 48 Thunderbolt
KUnit tests passed on QEMU virt with the default root compatible list
and with j614a and j614c added separately. Those tests have no physical
display or clock. A separate local simulation compiled the before and
after worker functions with synthetic reads and scheduler time. All 330
finite-deadline cases matched. The indefinite-wait checks covered the
12 s boundary, late readiness, a read error, cancellation and reference
balance.

With 90 µs reads, 125 µs sleeps and exact 50 ms scheduling, the first
ten seconds after the initial polling period required 15,678 reads in
the original model and 200 in the new one. Across 10,000 simulated
readiness times at 100 µs intervals after the transition, mean detection
latency increased from 16.43 ms to 25.08 ms. Both maxima were below
51 ms. This models an idle-path trade-off. The patch has yet to be
installed or measured on this machine. It does not repair the failed
display startup.

### Where the recorded callback paths diverge

All 81 starts with paired callbacks followed the same command order from
the last nonzero link-rate request before HPD through the first group 1
command 4 reply after selection. In group.command notation this was
`0.9 0.6 0.12 1.3 0.2 1.3 0.2 0.7 0.13 0.7 1.4`. Each call had a
matching reply with return code zero. The status field matched within
each pair and advanced by 0x100 modulo 0x10000 between calls.

All 47 surviving starts reached mode completion
without another compact callback on this endpoint. On all 34 early
terminations the controller began a second configuration sequence
1.918–3.463 ms after that last reply. It requested group 0 commands
15, 5, 12 and 9, in that order. The same four commands had appeared
during initial setup. Command 12 requested zero active lanes and
command 9 repeated the original rate request byte for byte. This
places a new configuration request before the termination and
shows no rate fallback in that request. The physical lane state
cannot be inferred from an acknowledged callback in bypass mode.

Two same-boot LG comparisons had matching 5120 × 2160 timings at
30 Hz, 10-bit RGB color selection, HBR3 requests and all 11 recorded
reply payloads. Each comparison included one early termination and
one surviving session. Matching includes the interface, group, command,
length, return code and up to 64 logged bytes, excluding timestamps
and the varying status tag. Some messages were 80 bytes long.
The incoming requests differed in the first word of group 1 command 3
and in one comparison also at byte 16 of group 1 command 4.

One comparison spanned a tunnel rebuild. In the other, the manager
had reported 25,920 Mb/s before both attempts, with no intervening
tunnel deactivation or new allocation logged. There was an intervening
software HPD cycle. Both starts reused live framebuffer state.
These observations narrow the next measurement to the state leading
into the second configuration sequence. They cannot determine what
the receiver saw or why the controller requested it.

On the latest LG attach, the last guarded zero and first value of 2
bracketed the input change between 49.36 ms before and 0.93 ms after
the firmware HPD assertion log. The first 2 was already present over
390 ms before the repeated configuration began. The last read ended
before the group 1 command 4 reply. Future captures should continue
guarded reads through mode completion and the first seconds of scanout.
An already pending bit can hide another event.

## Standards review and new measurements

The [DP and USB4 review](dp-usb4-review.md) covers first-hop time
synchronization, the predicted idle packet rate, mode and color
selection, and the order of DP teardown. It includes the next tests
and links to offline counter tools.
