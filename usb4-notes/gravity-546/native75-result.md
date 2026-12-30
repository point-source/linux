# Native75 display and downstream PCIe validation

Native75 boots the reviewed source and restores both original Linux
boot bundles automatically. Kernel artifacts, retained rollback, GRUB
default and all seven Apple read-only guards pass verification.
No additional reboot or macOS change was required.

The first automatic test stopped before tracing or relay action because
its new verifier wrongly required all three PCIe hosts to bind while
all ports were inactive. The CIO driver creates children only when a
port activates. A separate, independently reviewed scope checks live
device-tree declarations before attachment, then observes the active
port's bindings. Original programs, manifest and failed receipts remain
unchanged. This was a harness ordering error, not a kernel failure.

The new scope restored the direct LG at 72 Hz SDR with native EDID and
HBR3x4. Source preparation, one physical clock configuration, HPD order
and the first accepted zero-lane callback pass the guarded typed checks.
The camera exits normally, EDID checksums pass, and tracing closes
without loss. A subsequent normal 72 Hz RGB10 PQ modeset returns success;
both screens remain active with GOOD link status.

The front-left PCIe host and its DART bind on attachment. Normal LG
authorization enumerates its six external bridges below the Apple root.
This confirms the restored host description is functioning.

A separately observed downstream dock power-on and authorization
completes both USB4 PCIe paths while HDR stays active. PCI inventory
does not change, and the measured downstream hotplug interrupt
counters remain zero. The USB4 management path is working; PCIe
automatic discovery does not follow it.

One standard rescan scoped to the external root discovers ten
additional dock functions in about 0.1 seconds. Two USB controllers,
FireWire and Ethernet then lack usable BAR allocations because the
upstream bridge windows are too small. No endpoint driver binds.
This distinguishes automatic discovery from resource sizing.
The rescan supervisor has a final reporting NameError after the
successful actor, camera and snapshots; the original failure is
preserved and the hardware request is not repeated.

All six LG bridges were runtime-suspended before that rescan, while
the Apple root was active. This motivates a controlled comparison
using only normal runtime-PM policy controls. It does not yet prove
a wake or MSI-routing defect. The resource reservation change in 75
solves bus-number availability; it does not solve MMIO capacity.

The dock was subsequently powered off under a fresh camera/trace.
Its stale, unbound PCI subtree was removed through the normal PCI
core after identity and ancestry checks. LG 72 Hz HDR remains live.
No filesystem was mounted, repaired or written. Both source failures
and harness failures retain their original receipts.

The runtime-PM comparison restores automatic discovery: all six known LG
bridges are held runtime-active, the dock is powered on and authorized,
hotplug IRQ activity resumes, and all ten dock functions appear without
a manual rescan. HDR, the continuous camera and lossless tracing remain
healthy. Original power policies are restored afterward.

A fresh matched control starts with all six bridges back in automatic
policy and suspended, and no dock PCI devices present. Dock power-on and
authorization again produce no PCI discovery and no hotplug IRQ increase.
This A/B/A comparison establishes the runtime-PM dependency in the tested
chain. It does not identify the precise missing wake-forwarding mechanism.

The first cleanup after the positive case refused an incorrect expected
device count; no removal occurred. A separate observed cleanup pinned
the actual six bridge/four endpoint identities and removed the powered-off
unbound subtree normally. A planned control also stopped before any
hardware action while that stale tree prevented the required baseline.
Those failures remain unchanged; the final control uses a fresh scope.

Two generic changes are in preparation: runtime-PM policy limited to Apple
tunneled hosts, and allocation of dedicated host apertures through normal
PCI resource helpers. Review caught an overly broad initial D3 veto that
would also alter system suspend; it is being narrowed to runtime policy
before integration. Increased connected-bridge idle power remains an
interim limitation until native wake support is complete.

The separate compositor draft passes 21 actual-code isolated tests, also
under ASan/UBSan. Pristine-source and guard-removal controls fail at the
expected assertions. All direct libdrm imports are simulated or trapped,
with host DRM, sysfs and session access blocked. The installed compositor
is unchanged; full compositor/kernel integration remains untested.

The connected-host native75 RTC baseline also completed: about21.3seconds
elapsed,18.9actually suspended; both first wake modesets succeeded and
the accepted HBR3 idle budget was retained without physical-clock setup.
Full camera review shows wallpaper and LG OSD by about2.1seconds into
the post-wake clip. The initial midpoint-frame black reading was too early;
no recovery action was taken. A later passive capture also shows video.
The newly discovered dock hierarchy causes a prepared-parent warning and
PCI retraining during resume; its consequences remain separate coverage.

The integrated76 kernel and all seven actual PCI-core allocation fixture
cases now pass. Physical Apple/OWC validation awaits the next coordinated
boot and normal owner sign-in. The running system remains75.
