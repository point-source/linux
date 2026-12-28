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

## The state-clearing sequence

A later bounded capture recorded both the AP callback result and the
accepted pair after each call. Following the AV reconnect, HBR3 and four
lanes were accepted again. After 30.112 seconds the controller began a
new change, set the lanes and rate to zero, and completed that change.
No host reset operation caused this later zero. It is separate from
the original AV loss roughly one second after the first frame.

The idle-budget path previously required a logically inactive CRTC.
Here the desktop kept its CRTC active while the controller had already
invalidated and powered down its mode. The completed idle transition
therefore discarded the last accepted pair. A later ordinary modeset
could not pass validation and start fresh link preparation.

Retain the accepted pair for this invalid-mode case too, with the same
source, service, complete-transition and route-limit checks. This is a
proposal budget. Frame admission and final mode confirmation still need
a newly accepted active link. A valid active mode that loses its link,
an incomplete change and a changed service remain rejected.

The new regression failed on the original driver; the other 62 resume
cases passed. With the correction, all 161 cases in eight Apple display
and Thunderbolt suites passed in an isolated 16 KiB ARM64 guest with
memory sanitization and lock checking. This correction has not yet run
on physical hardware. It does not explain the earlier AV loss or make
the compositor schedule an automatic link-status retry.

## Native candidate for the retry correction

A fresh private native candidate includes 580c4ca804b5 and the preceding
integration. Its configuration changes only the release string from
the earlier native candidate. The complete source archive was audited.
The resulting EFI payload, Image, build notes and board were checked.
That same Image booted in a diskless, networkless virtual machine with
the intended tracing options, stopping at the expected absent root.

All 4,938 loadable modules retain the expected release and signature.
Debug data is stripped before signing. Every module's loadable sections
and BTF were compared with its built object and remained identical.
The module inventory is unchanged; packaged module bytes fell from
about 5,882 MiB to 395 MiB. The separate initramfs fell from about
175 MiB to 44 MiB while retaining the same 1,316 drivers, native inputs
and exact protection rules. Existing rollback images remain installed.

The board bytes match the earlier verified clock-resource tree. A new
separate boot entry and one-boot Linux tree transaction are installed,
with the distribution default unchanged and automatic restoration
prepared. Disposable-file tests cover partial writes and restoration.
The recorder closes its reader before releasing the tracer; the actual
close helper passed a real disposable tracing-instance check.

This candidate has not yet booted on physical hardware. Its next test
must distinguish retaining a proposal budget from confirming a new
active link and delivering changing pixels. The earlier AV loss and
automatic compositor retry remain separate open issues.

## Physical retry result on the new native candidate

The new private native kernel booted on the same T6041 system. Exact
image, configuration, modules, active board resource, restored original
Linux bundles, default and rollback checks passed. The passive startup
recorder closed normally with zero dropped or overrun counts. Direct
USB4 still reported two lanes at 20 Gb/s each way, and the camera worked.

A fresh attachment reproduced the short AV/HPD loss. On the subsequent
completed zero transition, a read-only post-change observation measured
active rate/lanes zero, saved HBR3/four-lane budget, no pending change,
active CRTC and invalid mode. This validates the corrected retention
condition on hardware, without treating the saved pair as an active link.

About 109 seconds after that zero transition, an ordinary same-timing
HDR request passed atomic validation. The controller selected 5120 by
2160 at approximately 72 Hz, RGB10 PQ, and HDR metadata became active.
External swaps completed. The short AV/HPD loss then recurred, and the
camera did not confirm changing patterns. The temporary SDR restoration
was attempted on the same owner. Thus the retry rejection is corrected,
while stable physical HDR output remains unvalidated.

The AV-interface hypothesis was checked separately. The expected started
callback and open work ran, and the ordinary object-fetch RPC returned
success. A response used 1,516 bytes, matching an earlier working private
capture. Neither a missing work item nor a failed object fetch explains
this observed reset. Changing that RPC's buffer size is unwarranted.

The one-second startup reset, long-inactivity preparation failure and
compositor retry policy remain separate investigations. The existing
firmware HPD-IRQ entry point already has callers in the direct Type-C
HPD paths. The missing connection is from the ACIO USB4 tunnel input,
rather than a missing notification helper throughout the driver.

The saved board description explicitly identifies both input interrupts.
An earlier Linux observation confirmed delivery on input zero, but could
not determine whether it indicated a level change or a status request.
A handler must inspect its owned event source instead of translating
every interrupt delivery into a firmware status notification. These
interrupts must remain separate from the NHI receive/transmit ring list.

An earlier manual acknowledgment and forwarding trial did not prevent
the short teardown. That is contrary evidence to retain. Missing generic
event handling still needs implementation, but its role in the present
reset is a hypothesis. A new bounded test needs current source/service
ownership and cancellation before power or route release. No such event
acknowledgment or forwarding was performed in this native validation.

## Separate next checks

The immediate event test should determine whether a verified pending
status event is consumed once and delivered to the current firmware
service, and whether that changes the short reset interval. Observe the
firmware response, actual mode lifetime and changing pixels. A successful
RPC alone does not establish that video recovered.

The long-inactivity preparation failure needs a separate comparison of
the firmware preparation result and ordered link callbacks, retaining
the same source and requested timing. Do not substitute the cached
proposal budget for a newly accepted active link.

The tunnel also still skips PHY configuration in the rate and lane
callbacks. Its source clock is prepared before those callbacks. Moving
clock control into the normal source lifetime and callback ordering is
separate implementation work, requiring validated operations and
supported rates. Neither the idle-budget fix nor an IRQ experiment
completes that architecture.
