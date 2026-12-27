# For Humans — USB4 DisplayPort release criteria

This is a development stack for Apple Silicon. The direct display works
at full tested speed. System wake can still leave the desktop waiting
on a display that disappeared. The evidence here covers the display
path on one machine. It cannot qualify the rest of a distribution kernel.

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
  We need to distinguish why DP OUT vanished from how Linux should
  recover when that happens.

See the [hardware and guest record](dp-integration.md). The public
driver at 3e40b256afa9 and host at eb41f98ad7ae pass the 113 cases
in the [arm64 guest](tools/test-display-stack.sh). They also link
with modules enabled and Apple DRM built in, without KUnit. The
display directory passes a W=1 rebuild. The withdrawal fix has
passed an ordinary unplug. Loss during wake is still open. The guest
uses simulated devices. The private test kernel carries a different
set of display changes.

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
   active path. Document each required platform limit. The display
   series has dropped its manual tunnel interface. The host still
   needs to shed its test controls and the temporary offer window.
   Explain or replace the remaining setup arguments. Preserve normal
   USB4 authorization policy.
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
