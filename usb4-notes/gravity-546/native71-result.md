# Native71: successful withdrawal; fabric timing regression identified

The exact new boot, original Linux bundle restoration, stock default,
retained rollback, seven Apple read-only guards and closed observers passed.
Cold RGB10 SDR72 still loses AV1.011937s after normal-mode success.

The initial capture proves the withdrawal fix: original HPD-low starts at
function-trace167.736661. AP21,5,12,9,6 and AP20 all acknowledge with no active
claim. HPD-low returns success at167.747115, about10.455ms; the journal
independently reports withdrawal0. The six closing outcomes are expected
cleanup. A fresh warm reconnect then admits a new source claim, prepares
the clock, asserts HPD and submits a frame. It still loses AV1.012454s after
normal mode. First AV loss precedes service teardown, DRM hotplug and the
later USB4 resource withdrawal.

An ordinary HDR retry on the stale link fails prepareLink; no accepted
external frame follows. A valid fresh HDR72 attachment with immediate50ms
desktop animation produces192 GTK draws and29 accepted external submissions.
AV still disappears1.013935s after normal, and the camera remains black.
Missing subsequent producer activity is therefore not a sufficient cause.
The first animation helper aborted before fullscreen placement and is
excluded; the corrected scope positively confirmed external placement.

A30Hz control is invalid: the configuration API returned before its
asynchronous modeset finished and the test supervisor powered off during
that operation. No fresh30Hz attachment occurred. This exposed an AP22
closing-notification rejection and a retained failed withdrawal. The owner
was preserved, the monitor remains off, and no reset/replay was attempted.
A separate source proposal is queued for that corner case, outside the next
video-regression comparison.

Source review finds a concrete lost policy between working56 and failed57:
the first validated Apple USB4 link stopped skipping CLx and stopped
disabling the host LowRes packet source before bidirectional timing.
Saved71 logs confirm CL0s/CL1 enabled and LowRes followed by HiFi-Uni.
Earlier bring-up records document HiFi-Uni failure, and failure with Bi plus
a running root packet source, followed by successful72Hz HDR with the
complete old policy. Identical physical-clock function bodies did not cover
these connection-manager decisions. The next kernel restores that policy
on the existing validated host scope; hardware causality remains to test.
