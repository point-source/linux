# For Humans — USB4 DisplayPort release criteria

This is a development stack for Apple Silicon. The direct display works
at full tested speed. One private build recovered automatically when
the DP path disappeared on wake. The trigger is still unknown. The
hardware evidence covers one machine and one recovered wake.

## What has worked

* A private build on T6041 drove one direct sink using its native EDID,
  HBR3 on four lanes and uncompressed 5120 by 2160 at 71.998 Hz.
  The first desktop mode was 10-bit RGB SDR. A temporary color request
  selected PQ and BT.2020 at the same timing. Camera patterns confirmed
  changing pixels in both modes. They cannot measure the transfer
  function or verify arbitrary mastering metadata on the wire.
* The same build powered down the external output, accepted zero lanes
  and rate, then restored it while the panel stayed active. The link
  checks passed before and after retraining.
* On a subsequent host wake the connection manager lost DP OUT with
  the router still present. The old scanout remained assigned. A pending
  flip stalled and a later replug did not clear the stale route. The
  test policy had stopped offering sources after first attachment.
* A newer private build reported the same loss. Successful withdrawal
  triggered a disconnect and the replacement waited for the old CRTC
  to drain. Both outputs worked after wake with a new external claim.
  The mode, color and changing pixels were verified after unlock.
  This trial allowed new source offers through wake and had no finite
  receiver deadline.

See the [hardware and guest record](dp-integration.md). The public
driver at 47da9112516d and host at 1cf543ad2385 pass the 113 cases
in the [arm64 guest](tools/test-display-stack.sh). Both built-in
drivers also link with KUnit off on 4 KiB and 16 KiB configurations.
Keep Apple DRM built in for this comparison. The guest uses simulated
devices. An additional local simulation covered cancellation and a
finite receiver timeout on either side of the old route release.
Physical testing with the proposed code and normal policy is pending.

## What must pass next

| Test | Observable result |
| --- | --- |
| Remove a live stream | One disconnect, pending flip completed, scanout disabled, then one release after hardware completion. Panel stays usable. No commit wait timeout. |
| Reconnect on the same boot | A fresh source and claim get the correct EDID, timing and color. Old work cannot change the new owner. Verify changing pixels. |
| Suspend with an active display | Wake restores usable screens without a layout reset, replug or helper. If the path disappears, keep the panel usable and accept a valid replacement. |
| Remove the sink behind a powered dock | The vanished path is released while the router and unrelated devices remain usable. Replacing the sink refreshes its identity and modes. |
| Change bandwidth | Lower rates, fewer lanes and shared traffic select a fitting format or reject the mode cleanly. Record accepted rate, lanes, timings and color together. |
| Change topology | Test other supported ports, native Type-C and physical HDMI contention. Reject unsupported simultaneous routes without disrupting the existing display. |

Recheck cold boot with a connected display, login, hotplug, blanking
and wake on the same proposed revision. Include an independent direct
sink and a dock. A second display previously showed horizontal lines
and short blackouts. Compare continuous optical observations against
link, flip and USB4 events at a matched mode. Isolated good frames
cannot close that issue. Keep dock PCIe enumeration and video results
separate.

## Requirements for enabling by default

1. Discover the route and its capabilities from the platform and the
   active path. The manual host and display interfaces and temporary
   offer window are gone. One read-only host parameter opts in to a
   single controller. Replace the fixed resources and explain the
   remaining setup arguments before broadening that scope. Preserve
   normal USB4 authorization policy.
2. Make startup, replacement and failure handling work through the
   kernel and standard desktop APIs. Bound negotiation, cancel stale
   work, balance power references and fail safely when a route is busy.
   Verify this with ordinary policy, including bandwidth allocation.
3. Retest the exact integrated patch set on the target configuration.
   Check other supported hardware and unaffected native display paths.
   Split the host, timing, display, routing and test changes by dependency.
   Keep private probes and test controls out of the submitted series.

The host revision above includes all four Gravity WIP bases checked
during this review. The standalone display series at 56d7f7ed23ad
is based on d6ebd54fbec7. The two timing patches end at 6b98b1b8aa09.
Neither series alone enables a tunnel. Recheck the bases before review.
