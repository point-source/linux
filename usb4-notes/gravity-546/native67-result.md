# Native67: initialization accepted, video loss remains

The new boot and automatic desktop-gated attachment completed. Original
Linux boot bundles were restored, the temporary selection retired, and
rollback, seven Apple read-only guards, parameters and helper masks passed.

The first external 5120x2160 at 72 Hz RGB10 SDR frame had one visible plane,
initialization flags 0x80000007 and successful submission. Initialization
committed at that accepted result. Swap id2 completed 17.343 ms after submit
within the function-trace clock. The real driver exercised the corrected
state transition; this was not merely a model result.

The AV interface still terminated 1.339267 s after mode selection, or 1.011763 s
after normal-mode success in the journal SOURCE clock. No Linux poweroff
preceded it. All 45 captured callbacks retained their current claim and
returned success. The framebuffer stayed retained as the current scanout.
Representative camera frames were black; changing pixels were not proved.

After republishing EDID, DRM/Mutter retained the active output with BAD link
status. A short ordinary redraw emitted six application draw events but no
new external producer events. A separate same-timing HDR request did perform
a modeset, but prepareLink failed before the later disconnect and withdrawal
timeout. Fourteen external encodes obtained no accepted submission. The
camera wrapper timed out; its device settings later restored. Both captures
closed with zero trace losses. These attempts are consumed.

A source comparison narrows the meaningful regression interval to working #56
and integrated #57. M4 wire layouts and frame copying are identical; the old
generic tunneled dispatcher also skipped physical PHY operations. The initial
startup failure predates the newer runtime IRQ forwarding and specialized
callback path. Reverting those later paths has no demonstrated basis.

The next focused comparison restores one hardware binding difference:
posted versus non-posted mapping of the same DP input register window.
This is a hypothesis tied to the working/failing integration boundary,
not a claimed cure. The independent invalid-mode DRM propagation gap remains
queued; forcing a modeset alone did not restore the provider in this test.

The host staging parent-entry assertion was corrected before installation.
Failed staging scopes were preserved, and fresh staging mechanically gated
installation on completion. Kernel/boot arguments and original VM payload
were unchanged. No consumed boot, VM, observer or relay attempt was repeated.
