# Restricted early-clock control on native63

The AV startup comparison completed once with current ownership and the
known reply, but first interface termination remained about 1.34 seconds.
The unknown AV method is absent from this next candidate, including its
AFK transport, callback, fields and test registration overlays.

The next experiment first measures a matched early-clock control. Both
phases use the same source/watch/callback framework and an explicit private
tunnel-only dispatcher. Native63 selects the existing early clock position;
a later separately coordinated build may change only the clock phase after
the control is interpreted. This separates guard/framework behavior from
the proposed placement change instead of assuming either one fixes video.

The private read-only flag appledrm.tunnel_only=1 selects a dispatcher with
no path to generic DPTX PHY configuration, mode setting or validation. Every
cache operation carries and rechecks a current source claim. Missing or
replaced claims cause an error or an explicit stateless cleanup reply, with
no cache or clock effect. Startup admission does not depend on connected,
HPD, clock readiness or the later publication of the mode port. Idle-budget
saving retains its separate mode-port ownership check.

The private read-only thunderbolt_apple.dp_clock_deferred=0 flag selects
EARLY. The same ensure-clock provider is callable during preparation and
the zero-lane callback; its consumed/ready state prevents a second physical
attempt. ARM and initial-indication handling are common. No new clock words,
live pulse, PHY bypass, timing, color or EDID override is introduced. The
normal input status-IRQ path stays uncapped. Physical HDMI and other native
routes are outside this private comparison. Source confirms that this
T6041 internal-panel path does not start a DPTX endpoint.

The exact 15-file candidate passed 199 cases across 10 ARM64 16 KiB guest
suites with KASAN and lock checking, exit zero and no runtime warnings.
Coverage includes subscription lookup before the domain mutex, unwatch and
replacement exclusion, current-watch lifetime/drain, pre-HPD clock admission,
restricted protocol/cache operations, malformed and replacement races,
and EARLY/LATE ordering, failure consumption and physical-call idempotence.
The full native-route ownership proposal remains separate and unqualified
for production; this private flag does not implement that policy.

Native source 7a605598114d was reconstructed from the non-AV control plus the
reviewed files, native configuration and an initial-helper tracing attribute.
All 96,528 files and 102 links match the exact source tree. Image/EFI/notes,
all 4,938 signed modules with allocated sections/BTF preserved, dependencies,
the byte-identical board/IRQ and protected 1,316-module initramfs pass. A
verified source/object cache and exact native artifacts are saved privately;
the local signing key is never published.

The actual Image passed a diskless, networkless VM with twelve exact boot
graph filters, fourteen typed observation targets, the read-only EARLY
flags, five readiness lines, zero tracing stderr and exit zero. One helper
was optimized into a constant-propagation clone without a BTF function.
The observation uses the enclosing preparation, guarded provider and actual
CIO clock boundaries to prove ordering; it labels inner nesting as
source-backed instead of inventing a typed attachment or changing the image.

Boot tracing includes the scalar AP-call event and private admission path
before user-space tracing can start. Its recorder will start the attachment
test only after a full deadline observation, zero drops and closed tracing.
The fresh first-clock scope then verifies ownership/flags and real tracing
readiness before its sole relay action. It separates physical CLOCK from
idempotent API calls and records the actual carried claim. Camera capture
starts early under the unprivileged user and existing video group, with no
permission or membership change; missing camera evidence remains explicit.

Installation and guarded one-boot selection completed. The distribution
kernel remains the default. Current and retained rollback images/modules,
all seven Apple read-only guards and both original Linux bundle backups
passed verification. A new passive observer traced before the sole monitor
power-off, then verified USB4 detachment, the active internal panel and
zero drops. All observers closed. The next action is the single warned
reboot. Early restoration will restore both original Linux bundles and
retire only the matching entry; automatic first-clock must pass its fresh
new-boot preflight before powering the monitor on once. No physical native63
result is claimed. No PR is open.
