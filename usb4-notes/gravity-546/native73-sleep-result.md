# Native73: suspend wake blocked by a missing link budget

For Humans.

Ordinary display power-off/on passes on73: both outputs become inactive,
then both kernel modesets succeed. HDR metadata remains enabled. This
isolates system suspend as a distinct failure from ordinary blanking.

The first intended timed-sleep run has an invalid harness. The systemctl
request returns before suspend begins; the supervisor cleared its alarm
and stopped recording prematurely. The owner later woke the machine and
reported both screens black, with panel recovery after LG removal. Its
persistent journal is retained, but it is not a traced automatic-wake
result. Original receipts remain unchanged and the scope is consumed.

A new corrected scope keeps the alarm and observers alive until the kernel
suspend counter changes and the sleep service finishes. It returns on the
same boot in20.584 seconds, with one additional successful suspend and no
new failed suspend. This proves automatic CPU wake, not display recovery.

The new read-only typed and function traces identify the first rejected
wake transaction. Both CRTCs change from disabled to enabled, with new mode
blobs; this is not a pure ACTIVE toggle. The panel connector check passes.
The external HDR connector check returnsEINVAL because mode availability
is false. The timing is unchanged and sink HDR, cached EDID and AV service
generations still match. The current retained route and its upper link
limit remain, but both active and saved idle rate/lane pairs are zero.
The external rejection aborts the entire atomic request before either
power-on callback. Subsequent event/pageflip failures can arise in DRM core
because the CRTCs remain inactive; they are not counted as repeated proof
of that same initial check.

Across device suspend the transmitter goes from HBR3x4 to zero. Its normal
will-change, zero-lane, zero-rate and did-change callback sequence occurs
while the connection manager is suspended. Source review finds that the
zero-lane shutdown unnecessarily asks the provider to ensure the clock.
The provider properly rejects preparation while hotplug work is stopped;
that error clears the proposed idle budget. The callback return at that
provider boundary was not recorded, so this final link is source-grounded
causality to validate in the next candidate, not an additional measured
errno claim.

A narrow candidate preserves the accepted idle proposal for an owned,
ordered zero-lane shutdown without a clock operation. Initial preparation,
nonzero settings, owner checks and final trained-link confirmation remain
required. A separate snapshot gap also discards retained route identity
when the desktop blanked before suspend, skipping the existing reprobe
path. Neither fix needs a fabricated active link, a maximum-limit fallback,
a GOOD property reset or a display-model exception.

Normal temporary desktop configuration followed by a panel-only power
cycle restores the internal CRTC without a cable change or driver-owner
reset. The LG remains attached but temporarily disabled in the desktop.
Permanent saved profiles are retained. Camera settings are restored and
all completed observers close with zero trace loss. Seven Apple read-only
guards, original Linux boot bundles, saved default and matching notes pass.
No reboot or PR is part of these measurements. The next kernel candidate
still needs hardware validation; general monitor and dock compatibility
remains open.
