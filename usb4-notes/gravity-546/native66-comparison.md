# Host-owned pre-HPD clock comparison66

Deferred-to-zero control65 armed the source successfully but never received
the lane request that would start its clock. No physical clock or mode
followed. It remains an unexercised timing comparison. Corrected EARLY64
reached the matched first mode, then its AV interface terminated about
1.346 seconds later. Neither result establishes an electrical failure.

Comparison66 moves the existing guarded clock ensure to a host-owned point:
after successful display setup, before the first HPD assertion. Preparation
still performs ARM and the initial acknowledgment. Later zero-lane requests
use the idempotent ensure. Clock words, PHY policy, rate/lane limits, normal
IRQ handling, saved profiles, timing, color and native EDID policy stay fixed.
The private deferred flag remains Y; no live pulse or rescue is added.

The original connection identity is captured before setup and checked between
RPCs, before phase publication, provider admission, error cleanup and pending
state updates. HPD/release completions cannot publish into a replacement
connection. Failure after setup uses the existing no-HPD withdrawal path,
including drain and failed-withdraw quarantine. The provider remains outside
spinlocks and domain recursion; the allowed serialized lifecycle/HPD context
is now documented and tested. This is host ownership, not a firmware epoch.

The exact model passed 224 cases in 11 ARM64 16 KiB KASAN/lockchecking suites
with no runtime warnings. All 208 previous cases, 26,946 differential byte
comparisons, 53,892 dispatches and 1,575 Neo exclusions remain. Sixteen new
host cases cover ordering, idempotence, reentrant callbacks, failure and
quarantine, replacement boundaries, pending identity and joined close/drain.
The preserved test-only before-fix run passed all original cases and failed
11 of 12 new host cases. A later compile caught a missing internal parameter;
the final signature correction and clean proof are preserved. Three inherited
TB KASAN fixture frame warnings are separate from the clean runtime result;
there are no new host/clock compile warnings.

Local native source c39365a8a36c applies the exact reviewed seventeen-file
package, a new configuration identity and the documented initial-helper
observation annotation. All 96,529 source files and 102 links match before
and after the single counter65-to66 build. Four inherited Rust atomic API
deprecations outside DP match65. All 4,938 signed modules preserve allocated
sections/BTF and dependencies; the board is byte-identical and the protected
1,316-module initramfs retains native SPI/SPI-HID and both unchanged rules.

The observer adds only two stable global functions: display-request completion
and HPD with its actual boolean argument. It must prove request success,
original-claim host ensure and physical clock success, then first HPD after
readiness. Later accepted zero-lane requests must not repeat the physical
operation. Eighty-eight local cases reject missing, stale, overlapping or
replayed boundaries and permit callbacks during the HPD RPC. Placement and
zero-lane anchors remain separate from the required independent matched-mode
comparison; none establishes electrical semantics or optical/HDR success.

The private transport restriction, native-route lifetime work, rate fallback
semantics and broader sink/platform validation remain production gates.
All four maintainer WIP heads were rechecked unchanged from the aligned base.
Private raw traces, camera scenes and signing-key caches are never published.
No physical66 result or production-ready support is claimed. No PR is open.

The exact native Image passed its first diskless/networkless VM: actual
release/counter and read-only Y/Y flags, fourteen exact startup roots,
sixteen typed targets, three scalar events closed, five READY lines, empty
stderr and exit zero. The compiled Linux call graph confirms the ensure is
out of line after the request and before the existing HPD wrapper, which
calls the observed global HPD function. No optimized helper ABI is assumed.
Exact artifacts and a 0600 source/object cache are saved privately.

The independently reviewed candidate is now installed and selected for one
new boot. Stock546 remains default; current65 and explicit64/63/62/61/60 plus
59/58/stock rollback remain pinned. Both original Linux bundles are backed
up for automatic restoration. A fresh live observer traced before the sole
monitor power-off and verified detached USB4, the active internal panel,
zero drops and closed tracing. All installed-file, ownership and seven Apple
guard checks passed. The next action is one warned reboot. On the new boot,
a complete closed startup record must precede fresh preflight/READY and the
one monitor power-on. No physical66 result is claimed.
