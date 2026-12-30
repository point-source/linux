# Native76 tunneled PCIe runtime and resource candidate

Late dock attachment exposed two independent failures on native75.
Runtime-suspended upstream bridges did not deliver automatic hotplug
discovery. Holding only those bridges active restored discovery and
interrupts; restoring automatic policy lost them again. A standard
external-host rescan separately discovered the dock but exposed
insufficient upstream MMIO windows.

Native76 implements two host-scoped policies. Apple tunneled hosts
keep hierarchy ports runtime-active until native wake/event delivery
is supported. The port driver uses one immutable predicate for its
probe/remove/shutdown references and runtime callbacks. Bridge D3
capability and PCI core system-sleep code remain unchanged. This is an
interim connected-device idle-power cost, not completed low-power support.

Dedicated single-root hosts can reserve their available memory
apertures through existing PCI allocation and hotplug distribution.
Assigned resources, shared roots, a root port's own unassigned MMIO
BAR or ROM, and conflicting allocations retain conservative fallback.
No monitor IDs, fixed addresses or dock-specific reservation size are
introduced. Other controllers keep their default policies.

Seven actual PCI-core/QEMU cases passed. At the ordinary 2 MiB hotplug
default, the baseline assigned none of four endpoint memory BARs.
The opted-in dedicated root assigned all four and bound all four xHCI
controllers. Repeat assignment was stable. Shared-root, own-BAR and
conflicting-claim cases preserved existing allocations and fallback.
I/O windows matched the baseline. These are emulated allocation tests,
not physical Apple or OWC validation.

The integrated native76 build passed. Checks cover 4938 signed ARM64
modules, their allocation/BTF sections and dependencies, EFI/Image/notes,
the exact source archive, all16 observer ABIs and 1316 initramfs modules.
The device tree is byte-identical to75. Existing display, PHY, timing,
source-loss, accepted idle budget and system-sleep capability code is
unchanged. Exact artifacts and one private build cache are preserved.
The kernel is not installed, selected or booted.

Native75 also completed a connected-host RTC wake baseline: 21.3 seconds
elapsed, including 18.9 seconds actually suspended. The accepted HBR3x4
idle proposal survived shutdown, both first wake modesets returned zero,
and HDR/GOOD output returned without a physical clock reconfiguration.
Full camera review shows wallpaper and monitor OSD during the same clip,
after about2.1 seconds of initial blanking at nominal30fps. A midpoint-only
frame initially led to an overly pessimistic optical reading; the full
clip supersedes it. No recovery modeset or link reset was performed.

That75 wake discovers the previously missed dock hierarchy during resume,
including a prepared-parent warning and PCI common-clock retraining.
This is a separate ordering observation, not proof of a picture fault.
Native76 must be tested with the complete hierarchy already discovered
before sleep, and with real endpoint drivers after successful allocation.

The requested Gravity USB/ATC/Type-C/Thunderbolt WIP foundation was audited
against current remote heads. Shared code remains aligned; no equivalent
runtime-PM or aperture policy was found in those heads. The independent
Mutter recovery draft passes21 isolated actual-code tests, sanitizer runs
and regression controls; the installed compositor remains unchanged.

The captured LG EDID advertises10bpc. Its current849.25MHz RGB10 mode has
a nominal25.48Gb/s pixel payload. RGB12 at the same timing would need
30.57Gb/s, beyond HBR3x4 coded payload25.92Gb/s. This is mode arithmetic,
not measured wire throughput or evidence of12-bit sink/firmware support.

Next: one coordinated76 boot and normal owner sign-in, direct video/HDR,
automatic dock discovery and BAR/driver assignment, normal hot-remove
and reattach, then connected-hierarchy s2idle. Review the full camera
clip before declaring optical success. Other ports, an upstream dock
chain, Dell and additional capabilities remain separate coverage.
No PR is open.

The accompanying zero-context source review diff requires
git apply --unidiff-zero against its matching integration base.
It is a review artifact, not the complete upstream submission series.
