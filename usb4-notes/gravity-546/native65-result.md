# Deferred-to-zero bootstrap result65

The new build and all boot/installed-file/rollback/guard checks passed.
The read-only deferred flag takes effect: source preparation performs ARM
and the initial acknowledgment, then returns successfully without starting
the physical clock. Its original source identity and limits remain current.

The required zero-lane callback never arrives. No physical clock operation,
external mode, EDID or runtime DP input IRQ appears in the complete bounded
capture. All twelve observed callbacks retain their admitted current claim
and return successfully; the first four match the corrected EARLY control.
This is an unexercised timing comparison, not a successful or failed video
comparison. It does not reproduce the earlier callback-compatibility error.

The deferred implementation waits for a firmware lane request to start the
clock, while the same provider also enables the DP input IRQ. Host setup and
HPD can proceed with the source armed but not clock-ready. The observations
therefore expose a startup dependency that this trigger does not resolve.
They do not identify an electrical failure or define opaque callback words.
A later Linux-owned boundary must supply any required clock before the
consumer needs it, with the existing source/claim and teardown checks intact.

Boot and runtime traces complete with zero loss counters and empty typed
stderr. Direct USB4 stays connected at 20 Gb/s on two lanes each direction;
the internal display stays active. The external display has no exported mode
or EDID. Camera capture completes, but no optical/HDR success is claimed.
Original Linux boot bundles are restored, the stock default and rollbacks
remain intact, and all seven Apple read-only guards pass. This attempt is
consumed; there is no live rescue, repeated clock pulse or repeated scope.

The next source review assesses a guarded clock ensure after successful
display setup and before the initial HPD assertion. This is a proposed causal
comparison, requiring independent source/model/native/observer checks before
any new hardware run. No production-ready support or PR is claimed.
