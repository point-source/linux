# Native73: original-source notification during interrupted modeset

For Humans.

Native72 recovers visible SDR/PQ72Hz video, reconnection and completed low/
high modesets. A separate previously observed source-loss corner remains:
the display can disappear while a modeset holds the HPD mutex. Rejecting its
device-not-responding notification leaves that firmware transaction waiting
before ordinary withdrawal can proceed.

Private73 acknowledges only that existing informational notification for
the original retained service, watch and cookie when its clock is closing
or its registered provider subscription is no longer current. A watch
reference protects the provider query outside the display link lock.
Ownership is rechecked before the existing bounded echo reply. The active
callback path and the complete working72 fabric timing policy are unchanged.

The change grants no clock claim, changes no hardware/cache/provider state,
and never clears a failed owner or replays an uncertain RPC. Independent
source review found no new lifetime or lock-order blocker. This is not
hardware validation.

The next fresh trial must establish actual overlap of source loss with a
modeset, then the original notification reply, ordinary modeset unwind,
successful withdrawal and a new visible connection. A missed overlap or
successful reply alone cannot establish the fix.
