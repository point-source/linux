# Native70: acknowledge the original withdrawal hint

The observed teardown rejected set_tiled_display_hints while the original
HPD-low RPC was pending. This callback already uses a bounded opaque echo
on the active path and requires no cache, provider or hardware operation.

Private70 snapshots the original watch and cookie for that command. If the
ordinary claim is0, it rechecks the service/port binding, retained watch,
nonzero cookie, tunnel service, port0 and WITHDRAW phase under the link lock.
Only that original withdrawal context receives the existing echo reply.
The watch pointer is compared without dereferencing it. Replacement or
unpublished service bindings remain rejected. All other dispatch paths and
clock/PHY/source-admission checks remain unchanged.

No new firmware method, field meaning or monitor predicate is introduced.
Configuration differs only in the kernel release. Native build and existing
observer preflight guard a new trial. The test target is successful teardown
and fresh source admission on a same-kernel reconnect, even if the separate
initial AV loss remains. No timeout success or optical result is assumed.
