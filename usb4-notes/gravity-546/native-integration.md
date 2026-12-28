# First native integration validation

The complete maintainer-aligned integration at b8174901ca63 was built
with a separate native configuration and booted on T6041. This is a
hardware result for the integrated source, rather than a subset
backported to an older private kernel. The distribution default and
previous rollback were retained. The temporary board-tree substitution
was restored on disk after boot. The running tree contains the named
DP input clock resource. The seven Apple storage read-only guards held.

The internal panel and input device nodes appeared. Physical keyboard
and trackpad exercise was not independently recorded. The direct USB4
route reported two lanes at 20 Gb/s in each direction, and its DP path
budget supported HBR3 with four lanes. Native EDID contained three
checksum-valid blocks. No old display helper ran during these checks.

## Startup is still failing

Automatic startup selected 5120 by 2160 at approximately 72 Hz,
849.25 MHz, RGB10 SDR. Two external frames completed across the initial
mode selections. About one second after each first completed frame,
the controller reported its AV video interface terminated and HPD
removed. It later reported HPD high again. No host display-power-off
call appeared in the startup trace. The camera subsequently showed
black although the compositor still described an active output.

One new direct attachment reproduced this behavior. The host issued
one initial HPD assertion. No subsequent host deassertion, release or
display-power-off call appeared in the bounded capture. An external
frame completed before the AV interface disappeared. The direct USB4
transport remained present. This separates AV/HPD loss from source
withdrawal, but does not identify the origin of the loss.

The startup recorder captured 120 seconds and then failed its cleanup
because it tried to change tracer while its trace-pipe descriptor was
open. Cleanup was completed separately after its process had exited.
The original failure was preserved. All CPU dropped and overrun
counters were zero. Later per-instance observers closed normally.

## Recovery rejection is measured

The connector remained assigned and active with bad link status.
Temporary same-timing HDR and SDR requests reached the compositor, but
its atomic commits returned invalid argument. Function tracing showed
all property setters succeeded. The driver mode-availability check
returned false, and no external modeset or new frame followed. Panel
frames continued successfully. Saved display profiles were unchanged.

A separate read-only typed observation at the locked link selector
measured the following for both requests:

| Driver state | Observation |
| --- | --- |
| Mode port and current port | Same |
| Port service and tunnel service | Same |
| Tunnel retiring or link change pending | Neither |
| Route ceiling | HBR3, four lanes |
| Accepted active link | Zero rate, zero lanes |
| Completed idle link budget | Zero rate, zero lanes |
| Virtual HPD | Asserted |
| CRTC and confirmed mode | Active CRTC, invalid mode |

Thus route capacity alone cannot explain the retry. The accepted link
state is zero despite the live route ceiling. Entry into a rate-setting
callback is insufficient proof that this state remains available later.
Trace the state-clearing operation and its caller before proposing a
capacity fallback or weakening stream admission. Independently identify
the earlier AV/HPD loss. A compositor link-status retry cannot repair an
atomic check that rejects the mode before the driver can enable it.

The integrated driver remains experimental. These results do not
validate continuous video, HDR, long inactivity or system wake on this
native build. They also do not replace the earlier private-build
observations in [wake.md](wake.md).
