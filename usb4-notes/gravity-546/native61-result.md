# For Humans — continuous input status result on native 61

Native 61 booted once. Its restore, boot recorder and fresh attachment
observer finished successfully. Both original Linux bundles are restored,
the temporary entry is retired, the distribution default remains, and all
seven Apple read-only guards pass. Notes, modules, rollback, IRQ resources,
protected initramfs, helper masks and profiles passed matching verification.
No old boot or consumed observer was repeated.

## What the comparison establishes

The only functional change from native 60 was removing its one-status-ACK
limit. Clock programming and placement, timing, color, native EDID policy
and service startup were unchanged. The initial helper again completed
once for the matching source. Three input status interrupts were then
acknowledged and delivered to the exact current claim and firmware service.
All three RPCs returned zero, with valid source and owner metadata. The
second notification completed while a mode was valid, before the first
reset. The third completed after the reset during mode recovery.

Observers closed with no dropped/overrun records and empty typed stderr.
USB4 remained two lanes at 20 Gb/s in each direction. First selected mode
was 5120x2160 at 72 Hz, RGB10 SDR. The normal driver now continues beyond
the former private cap; these are actual callbacks rather than occasional
samples of interrupt state.

The first AV termination still occurred 1.340 seconds after mode selection,
then HPD went low and later high. Servicing the observed additional status
requests therefore did not prevent that first reset. At approximately
83 seconds, a later runtime HPD-level event was unsupported and disabled
the interrupt. That is an open event-handling gap, but it occurred after
the first reset and must not be treated as its initiator.

At the observation end the EDID was absent after withdrawal. The camera
could not open during startup; a separate same-owner user capture after
login returned 92 valid JPEG frames, restored its settings and showed a
black monitor in an inspected frame. The internal panel remained active.
No stable video, HDR or full interoperability success is claimed.

## Dependency tests and remaining work

| Question | Evidence | Consequence |
| --- | --- | --- |
| Does the initial indication block status delivery? | Native 59 stopped on event one; corrected 60/61 acknowledge the initial indication and deliver status. | Initial handling is a verified fix. |
| Would additional status delivery prevent the first reset? | Native 61 delivered three notifications successfully; the first reset persisted. | The observed status requests alone do not explain that reset. |
| Is intermediate accepted state 30/0 a training failure? | The working reference also reaches it before setting four lanes. | It is not an independent measurement of failed training. |
| Is the initial frame blocked entirely? | The prior matched control submitted and completed an external swap. | Frame completion alone cannot establish optical output. |
| Is the existing AV properties fetch missing? | Its work and RPC already ran with the expected response size. | Do not change its predicate or buffer size on that theory. |

The next small experiment concerns a separate video-service transaction
present in accepted owned reference traces and absent from Linux. Its
method semantics remain unknown; a previously working candidate lacked
it too. Keep it private, once-only and isolated from clocks and color.
The first AV draft passed 175 guest cases, but review found a publication
race between snapshot and transmit enqueue that those tests did not cover.
A guarded enqueue and additional race regressions are required before any
native test. A successful transport reply will not prove its semantic role.

The larger callback-clock migration is saved separately. It must preserve
source power, active-tunnel identity and watch lifetime, and drain a clock
operation before route release without holding a global mutex during PHY
polling. Its remaining fixtures and race tests have not run. Do not mix
that draft into the AV comparison or treat it as a verified video fix.

Runtime HPD-level handling, late preparation, wake, Dell behavior, other
ports/machines, dock coexistence and broad rate/color validation remain.
No pull request is open.
