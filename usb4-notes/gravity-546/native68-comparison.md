# Native68: DP input mapping comparison

Working56 used a posted DP input mapping. The integrated #57 driver obtains
the same register window through a named resource that inherits non-posted
mapping attributes. The first AV startup failure already appeared on #57.
Linux source comparison finds matching CPU physical addresses, register
sequence, core/power mappings and controller/PHY graph.

This private #68 candidate copies that DP input resource locally, clears its
non-posted mapping flag, and calls the same managed mapping helper. The
platform resource remains unchanged. Reservation, managed unmap, bounds,
addresses, provider ownership, clock placement, IRQ handling and #67 frame
initialization logic are retained. There is no monitor or chain predicate.

Configuration differs only in the build version. Native build, package,
protected initramfs and observer ABI checks precede the new hardware trial.
Existing live observer preflight and READY must pass before monitor power-on.
No new VM result is claimed. Hardware improvement remains unproved until
the new attachment; additional test coverage and cleanup are deferred.
