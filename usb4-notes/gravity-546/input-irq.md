# For Humans — USB4 DisplayPort input status interrupts

The Apple USB4 input now has a separate path for verified HPD status
requests. Direct Type-C paths already call the firmware notification
helper; the missing connection was from the USB4 input.

The board supplies a named input interrupt independently of the NHI
ring list. The NHI requests it disabled and enables it only after the
matching source preparation succeeds. The source activation and powered
router lifetime guard register access. Source withdrawal disables the
IRQ; NHI removal drains and releases its thread before ACIO powers down.
Older trees without the optional interrupt retain clock-only behavior.

The first implementation recognizes only the validated status-request
event. It clears only that write-one-to-clear bit. A different pending
value disables the IRQ without speculative acknowledgment. Ordinary
fabric loss still owns connector withdrawal; an IRQ is not an unplug.

The connection manager acknowledges and queues status work under the
same subscription lock used by unwatch. The consumer's immutable watch
retains the activation, claim and firmware service. Its worker rechecks
those identities under the display lifecycle and HPD locks, then calls
the existing firmware helper without the domain lock. No confirmed video
mode is required: a status request can precede the first mode or follow
mode loss. Unwatch drains both loss and IRQ work outside their locks.

## Validation and remaining scope

All 169 cases in eight suites passed in a diskless, networkless ARM64
guest with 16 KiB pages, KASAN and lock checking. Eight new cases cover
event decoding, subscriptions and coalescing, source replacement,
a missing video mode, stale services, teardown and RPC failure. The
existing 161 cases continue to pass. The binding and compiled board were
validated together with the earlier clock-only board descriptions.

No physical IRQ result is claimed yet. The first native test is planned
with a private one-event bound per activation and fresh observation of
the acknowledgment, firmware call, mode lifetime and changing pixels.
The normal source has no such one-event limit. It does not change link
rate answers, HPD capability answers, clock sequencing or color policy.

This is incomplete input-event support, and is not established as the
cause of the short AV reset. An earlier manual forwarding trial did not
prevent that reset. Preserve that contrary result. Long-inactivity
preparation, compositor retry and callback-owned clock configuration
remain separate investigations.

The pending-mode regression also covers resuming, awaiting the first
mode, and masked high/low callbacks during a modeset. The initial IRQ
gate incorrectly required the steady asserted state. All four states
still have a current input owner and must permit status maintenance.
The new case failed on that gate while the other 67 resume cases passed.
Use the existing tunnel-active snapshot; OFF and retiring owners remain
rejected. This does not confirm a mode or admit a frame.
