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

One standard rescan scoped to the external root discovers eleven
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
a wake or MSI-routing defect. The resource reservation change in75
solves bus-number availability; it does not solve MMIO capacity.

The dock was subsequently powered off under a fresh camera/trace.
Its stale, unbound PCI subtree was removed through the normal PCI
core after identity and ancestry checks. LG 72 Hz HDR remains live.
No filesystem was mounted, repaired or written. Both source failures
and harness failures retain their original receipts.

Next: test automatic dock discovery while the known LG bridges are
held active, then restore their original policies. In parallel,
prepare a generic bridge resource-allocation fix and validate the
separate compositor recovery draft in isolation. No PR is open.
