# Corrected restricted EARLY-clock control64

Native63 executed the early physical CLOCK once, but its private dispatcher
returned an unsupported-method error for current-claim callback 26. The
existing driver acknowledges that callback without PHY or cache effects.
The required zero-lane callback and display mode never followed. That was
a blocked control, not evidence about early versus deferred clock timing.

This corrected control preserves existing stateless response behavior under
the same captured-current-claim restriction. It covers opaque group 0
defaults, non-Neo group 1 replies, typed field/tail layouts, drive replies,
SET replies and harmless malformed-size return behavior. It adds no semantic
name for callback 26 or other opaque data. Unowned/default and Neo paths stay
excluded; every state mutation remains claim-checked and generic DPTX PHY
operations remain unreachable in the private dispatcher.

Independent differential tests use the actual legacy dispatcher against the
private dispatcher, seeded reply buffers, asymmetric lengths, canaries,
cache snapshots and provider counters. The previous backend failed six
compatibility classes while its earlier 199 cases remained green. The final
corrected source passed 208 cases in 10 ARM64 16 KiB KASAN/lockchecking suites,
including 26,946 byte comparisons, 53,892 dispatches and 1,575 Neo exclusions.
All asserted matrix counts completed, with no runtime warnings. The compile
also has no warnings after a test-buffer stack allocation was moved to heap.

Only the dispatcher, its shared reply helper and tests differ from63's
functional source. The source provider, watch, clock words and flags are
unchanged. Native64 remains EARLY: tunnel_only=Y, dp_clock_deferred=N,
bypass=N,max_refresh=30, saved timing/color/profiles and native EDID policy.
No AV22 experiment remains. Deferred65 is conditional on interpreting a valid
EARLY64 control; no late timing conclusion follows from63.

Native source 8573f8b385bc is committed locally. The exact native tree is
audited separately from the guest manifest; its one initial-helper noinline
annotation is explicit. The complete 15-file source approval and 208-case
proof are frozen. Native Image/EFI/notes, all 4,938 signed modules with
allocated sections/BTF preserved, byte-identical board/IRQ and protected
1,316-module initramfs passed. The actual Image passed a diskless/networkless
VM with twelve graph roots, fourteen exact typed targets, both read-only
control flags, five READY lines, zero stderr and exit zero. Source/object
cache and exact artifacts are saved privately; the cache is 0600 and contains
a local signing key that is never published. The hardware scope keeps HDMI
and OWC disconnected, with the verified T6041 internal-panel path preserved.

The observer retains the physical-provider/current-token/zero-lane anchors,
normal continuous IRQs, boot completeness and zero-drop gates. It decodes
reply status only at source-defined offsets and does not label opaque words
as success. Early 12-second camera capture runs under the unprivileged user
and existing video group, with no permission or membership change. Scene
images remain private. No physical64 result or production support is claimed.
No PR is open.

The candidate is now installed and selected for one new boot. Stock546
remains default; current63 and62/61/60 plus59/58/stock rollback are pinned.
Both original Linux bundles are backed up for automatic early restoration.
A fresh observer traced before the sole paired monitor power-off, then
verified detached USB4, the active internal panel and zero drops. All
observers closed. The next action is the single warned reboot; automatic
first-clock must verify the new boot and live tracing before its one
monitor power-on. No physical64 result is claimed and no PR is opened.
