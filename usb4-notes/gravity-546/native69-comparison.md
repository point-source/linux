# Native69: restore earlier notification registration eligibility

The first failing integrated57 kernel changed Init2 registration from
eligible internal panels to all M4/M4Max engines, including external
engines without a panel. It sends the existing A035 notification list.
The known-working56 source used a panel/VRR eligibility predicate instead.

This private69 comparison restores that exact earlier predicate on68.
Only the decision to send the existing registration changes. Its payload,
method, callback handlers, outer chip match and first-client-open sequence
are retained. A18Pro keeps its existing panel exception. The notification
indices remain opaque; no new meaning or firmware command is invented.

All68 transport, ownership, IRQ, clock, mapping and frame-initialization
behavior remains. Build version is the sole configuration change. Basic
native build/boot/ABI checks and the existing live observer preflight guard
the hardware trial. Additional coverage and cleanup remain deferred.
This is a regression comparison; hardware improvement is unproved.
