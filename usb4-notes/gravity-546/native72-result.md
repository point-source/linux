# Native72: visible72Hz video, HDR and reconnect recovered

For Humans.

Restoring the earlier first-link fabric timing policy recovered the direct
LG display on the current integration. The new boot's normal CM logs show
the peer requesting HiFi bidirectional timing, the host TMU disabled before
synchronization, and the firmware packet interval0. The link remains CLx
disabled although the global CLx permission is still enabled.

The first mode is5120x2160 at72Hz, RGB10 SDR. The existing typed observer
records accepted raw link rate30 and4lanes. The camera shows the desktop.
The former roughly one-second AV termination does not recur in the capture.

A normal same-link mode change then selects RGB10 PQ HDR at the same
resolution/refresh. It reaches normal mode and221 external submissions are
accepted. The corrected optical application draws198 changing frames, and
the camera records red, green and blue transitions. Five zero-length webcam
records are excluded from image decoding;477 JPEG frames decode and the
camera's prior format/frame-rate settings are restored. Optical content
change is established independently of submission metadata.

One fresh relay reconnect releases the live HDR source with withdrawal0
in73.385ms, then performs new source preparation, clock and HPD successfully.
The new attachment again requests HiFi-Bi with the root disabled, selects
72Hz PQ HDR and returns visible desktop video on camera. Two immediate busy
claim attempts during teardown do not bypass ownership; a later fresh claim
is accepted normally.

A final normal modeset round trip selects30Hz RGB10 SDR, then72Hz RGB10 PQ.
Both kernel modeset returns are0 before the supervisor proceeds. DRM HDR
metadata is absent at30SDR and present with BT.2020 colorspace at72HDR.
Both reach normal mode, with no AV termination recorded in the scope.
No relay action overlaps these modesets. Saved display profiles are unchanged.

All functional scopes have closed observers with zero trace losses.
The exact native boot, original Linux bundle restoration, stock default,
retained rollback and all seven Apple read-only guards passed afterward.
The initial scope has no HPD-IRQ events, so it does not newly prove IRQ
forwarding; it preserves the existing verified routing and driver path.

The comparison isolates the complete restored timing policy as the change
that recovers this regression on the tested setup. It does not individually
isolate its two policy components or establish universal compatibility.
Other controllers, docks, displays and USB4v2 enhanced timing remain to test.
The optional callback and validated hardware scope need upstream review.
The prior unplug-during-modeset AP22 corner case remains queued separately.

The source-only diffs below apply to their matching private integration
sources and are supplied for review; they are not a standalone upstream
series. The stored diffs use zero context; applying them to their exact
integration bases requires git apply --unidiff-zero. They contain no local
trace, scene image or signing material:

- [Restored first-link timing policy](patches/native72-first-link-timing.patch)
- [Retained-owner teardown notifications](patches/native71-withdraw-notifications.patch)
