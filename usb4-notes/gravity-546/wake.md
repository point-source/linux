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
| System sleep, 136.67 s or longer | 7 | 574.1–582.0 ms | Down |

Three software revisions appear on both sides of the sleep split.
Every longer sleep in this sample had a link preparation failure
564.7–573.6 ms after display power-on. The failure preceded the mode
request. The controller reported a low during the modeset and the
requested timing with link down. The connection manager then lost the
DP OUT resource for 2.71–2.78 s. There was no corresponding DP OUT
loss after any of the shorter sleeps. A retained transport alone
does not guarantee that the desktop restored a working display.

The durations are estimates of time excluded from Linux monotonic time.
The other intervals use differences between kernel message source
timestamps. The comparison uses one display, different builds and
several recovery policies. It cannot identify a timeout, the component
responsible, or a universal sleep threshold. Do not add a delay or a
display quirk based on these observations.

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

## Next comparison

The longest matching display-only control lasted under 11 seconds.
A long display-only blank with the host awake would help distinguish
display inactivity from a system sleep effect. Preserve the mode,
monitor, cable and USB4 route. Correlate display power, transmitter
requests, controller callbacks, the result accepted by DRM and any
DP OUT change. Count a new claim as replacement, even when it uses
the same router. Verify the picture independently of link and mode
status.
