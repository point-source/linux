# For Humans — initial input indication and status IRQ comparison

Native 59 received input event 0x1 immediately after source preparation.
Its IRQ handler intentionally stopped on that unimplemented event, so
there was no later accepted status request or firmware notification.
The short AV reset persisted. This is evidence of an incomplete input
contract, not proof of the reset's cause.

## Narrow initialization correction

The owned working hardware reference shows input enable, pending value
1 and status value 5, a second pending read, then write-back of those
same pending and status values. This follows an early reset/power
preamble and precedes the later PLL programming. Separate pending value
2 with status 4 is acknowledged later before the status notification.
The current setup deliberately leaves the initial event pending.

The public GPL [input driver reference](https://github.com/aurora-silicon/linux/blob/6a01e3c3604c/drivers/thunderbolt/apple.c)
also identifies bit zero as an HPD-level change, bit one as the sink IRQ,
and status bit two as the HPD level. Its broader state machine is not
imported here. The owned trace establishes the exact initial transaction
used by this narrower T6041 implementation.

After one-shot input arming and before its CLOCK operation, acknowledge
only pending 1 with status 5 for the same armed, not-yet-consumed source.
Require an equal second pending read, write those verified values and
check that the initial pending bit cleared. A failed transaction consumes
the attempt; it cannot be replayed. Other combinations remain untouched.
No HPD toggle or firmware IRQ is sent by this initialization operation.
Rate, lane, PLL words, timing, color policy and runtime event decoding
are unchanged.

Equal pending reads do not guarantee an atomic HPD-level snapshot.
Runtime low/high handling is still incomplete; the narrow initialization
rule must not be used to acknowledge a later level change. The existing
handler still stops on unsupported runtime events.

## Validation and next physical test

All 170 cases in eight 16 KiB ARM64 suites passed with KASAN and lock
checking. The new case covers the initial match, zero or stale owner,
unarmed/consumed source, different status, mixed events and the same
indication after clocking. These predicate tests do not exercise physical
MMIO ordering or failed-clear consumption. That boundary remains part
of the bounded native comparison.

Independent source and boot-transaction reviews found no blocker for
that comparison. Native 60 was built without resetting the prior build
counter. Its source archive, EFI wrapper, Image, notes, native inputs and
4,938 signed modules were checked, including unchanged loadable sections
and BTF. The compiled board is byte-identical to native 59. The protected
initramfs has the same native module set and exact read-only guard rules.
The actual native Image booted diskless and networkless. Its exact typed
probes loaded in a separate virtual boot with exit zero, five readiness
messages and empty stderr.

The local physical candidate retains the one-status-ACK bound per input
activation and makes the initial helper visible to observation. These are
private lab changes, absent from the normal source. No native 60 hardware
result is claimed. The new boot must first restore the original Linux
bundles, retire its temporary entry, verify provenance and guards, and
close its passive recorder. An exact-source preflight on that actual
boot must finish before the fresh hardware observer can turn the paired
monitor on once.

Distinguish helper return zero (no matching initial state), one (initial
acknowledgment completed), and negative failure. Then independently
check the status ACK, source/service identities and firmware reply,
mode lifetime, swaps, USB4 and camera. A helper return of one alone does
not validate stable pixels, HDR or a solution to the AV reset. A return
of zero would falsify the assumed pre-clock state on that attachment.
