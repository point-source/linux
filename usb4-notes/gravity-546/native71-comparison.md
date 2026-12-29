# Native71: complete the original-owner inactive-sink reply

Native70 acknowledged the original tiled-hints callback and progressed to
logical link shutdown. It then rejected inactive_sink_detected during the
same HPD-low withdrawal, leaving the RPC timed out and the failed owner
retained. The fresh trace identifies the next rejected protocol step.

Private71 adds only that notification to the existing stateless withdrawal
reply predicate. Both commands require group0, no active claim, the same
bound service/port0, original nonnull retained watch, nonzero host cookie,
tunnel service and WITHDRAW phase rechecked under the link lock. The existing
bounded opaque echo remains the reply. Active handling, all other stale
checks, provider/clock admission and failed-withdrawal retention are unchanged.

No new firmware method, opaque-field interpretation, monitor-specific rule
or forced reset is introduced. Configuration changes only the release.
The target is a successful original withdrawal and a new source admission
on the next same-kernel reconnect. The separate cold initial AV loss remains
open; no hardware improvement is presumed from the source change.
