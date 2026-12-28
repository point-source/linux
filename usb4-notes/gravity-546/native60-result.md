# For Humans — native 60 initial and status IRQ result

Native 60 booted once. Restore, boot recording and the one-shot attachment
observer completed successfully. The matching boot entry is retired; both
original Linux bundles are restored, the distribution default unchanged,
and all seven Apple storage read-only guards pass. Current and retained
kernel files, notes, module trees, rules, service masks and profiles agree.
No additional reboot, old observer or relay action was repeated.

## Physical input-event result

The initial helper returned one for the matching armed, not-yet-consumed
source. A separate status event then reached the input handler. It was
acknowledged once for that activation and delivered to the current claim
and exact firmware service. The firmware IRQ notification returned zero.
It ran while the first mode was still invalid, exercising the earlier
pending-mode gate correction. Both initial and status handling are now
physically verified for this bounded activation. The public driver does
not have the private one-status-event limit. The bounded result does not
exclude an effect from later unserviced requests. The next comparison
removes that test cap while keeping clock, timing and color unchanged;
the owned working reference contains two closely spaced status events.

The actual-boot typed preflight passed before monitor power-on. Function
and typed observers closed with zero drops or overruns and empty typed
stderr. Native EDID contained three valid blocks. USB4 negotiated two
20 Gb/s lanes in each direction. The first selected mode was 5120x2160
at 72 Hz with RGB10 SDR; HDR was not requested by this comparison.

## Video remains unresolved

The AV interface terminated approximately 1.343 seconds after mode
selection, followed by HPD low and later high. Successful IRQ delivery
therefore did not cure the short reset. One external swap submitted and
completed before the termination, so initial frame admission did not
block every frame. Completed swaps do not establish physical pixels.

The startup camera subprocess could not open the device and recorded no
frames. A separate same-owner capture after login succeeded with 92 valid
JPEG frames, restored its camera format and showed a black monitor in an
inspected frame. The internal panel remained active. After a long idle,
a later mode request again reached firmware preparation failure followed
by source withdrawal. The user desktop then had only the internal output.
These are separate short-startup and late-preparation defects.

The observer's LINK line samples DID_CHANGE_LINK_CONFIG, not a link getter
or independent measurement of training. The accepted software snapshot
30/0 at that point also occurs in the working native reference: rate 30
is accepted, DID_CHANGE follows, then the lane count is set to four.
Do not treat that intermediate snapshot as evidence of failed training.

## Next discriminating work

The clock-placement comparison is grounded in callback timing: the owned
working reference applies the later PLL block during SetActiveLanes(0),
then routes the crossbar during SetLinkRate. The current source applies
its one-shot clock block earlier in NHI preparation and bypasses normal
PHY callbacks for the tunnel. Correcting this requires a prepared-source
provider API and teardown-safe ownership, not enabling the ordinary
Type-C PHY path, which could change the USB4 mode. An isolated design and
candidate are being reviewed with no live clock replay.

A separate AV review found a native video-service transaction absent from
Linux, with an accepted request/reply and state reports in an owned trace.
Its exact semantics remain unnamed. A previously working candidate did
not send it either, so it cannot be declared universally necessary. A
small private comparison may test that transaction with current-service,
activation and retirement guards while clocks and color remain unchanged.
Do not combine the two hypotheses or claim either explains the reset yet.

Known gaps remain: runtime HPD-level handling, source clock lifecycle,
late preparation and wake, Dell tearing/blackouts, other ports/machines,
dock coexistence and broad rate/color validation. No pull request is open.
