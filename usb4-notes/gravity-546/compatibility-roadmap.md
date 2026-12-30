# Gravity USB4 DisplayPort compatibility roadmap

The current tested private kernel is75. Candidate76 is built and awaits
physical boot validation. Direct LG on the tested T6041
front-left port has working native EDID, HBR3x4,72Hz RGB10 SDR and normal
72Hz PQ HDR selection, reconnect and retained-link sleep recovery. The
interrupted-modeset source-loss fix was exercised on73 and is retained.
These are concrete bring-up results, not universal compatibility.

| Area | Current evidence | Next step |
| --- | --- | --- |
| Video transport |72 restored the missing fabric timing policy; visible video and normal modes work. | Validate other ports and monitor/router types. |
| Source loss during modeset |73 acknowledges the retained retired-source notification, unwinds and reconnects. | Retain ownership/lifetime checks in the production integration. |
| Retained-link sleep |74 preserves an ordered idle proposal and blanked recovery claim; both screens return after the full timed suspend at72Hz HDR. | Cover different chains and removal while asleep when the physical setup is available. |
| Power policy | Retained-link s2idle is validated; full low-power and CLx behavior is not. | Validate idle power and normal PM before enabling production defaults. |
| Normal reconnect |74 cleanly withdraws before a fresh source activation and returns to72Hz HDR. | Add the downstream OWC dock, then upstream-dock display routing. |
| Desktop recovery metadata | Mutter50.7 source review finds no standard link-status recovery handling. | The isolated actual-code draft passes 21 tests and sanitizer/control runs; complete event/thread/renderer integration without a kernel GOOD reset. |
| Generic monitor support | Direct LG is verified; Dell is currently unavailable. | Recheck Dell blackouts/lines on the fixed timing base and cover mode, format and capability differences. |
| Dock/data coexistence | 75 restores missing host descriptions; late discovery depends on bridge runtime PM, and dock BARs need larger windows. | Observe router, cached PCI resources, IRQ, USB and display health during coordinated OWC attachment; then concurrent data traffic. |
| HPD-IRQ | Initial acknowledgment and guarded source/teardown paths exist; recent captures did not exercise end-to-end sink IRQ forwarding. | Capture a real sink service event through normal driver paths. |
| Production integration | Running code still uses private lab integration and explicit controls. | Align the source series with maintainer branches, resolve connector/route identity, remove lab dependencies and enable supported hardware through normal capability paths. |
| Color and optional features | Firmware PQ presets and link-budget filtering work in the tested modes. | Complete generic metadata/format coverage; assess DSC, MST and audio where hardware/firmware support them. |
| Regression checks | Native source/image/ABI/boot/rollback checks pass; focused fixture changes are queued. | The ARM64 clock suite passes 45 cases; validate the new PCI resource and runtime policy paths next. |

Current topology is laptop -> LG -> OWC. Independent monitor and dock
power controls permit unattended downstream testing. A/B/A comparison
shows that automatic discovery returns while the LG bridges stay active
and disappears again with their restored automatic suspended policy.
One normal external-host PCI rescan separately proves the dock transport
and exposes MMIO allocation failures. Ten new functions are involved,
not eleven: six bridges and four endpoints.

Candidate76 combines independently reviewed runtime-only
policy and generic dedicated-host aperture allocation. It is built and checked; source review and seven actual PCI-core allocation
fixture cases pass. The next reboot
awaits the owner's return; no physical rewiring is required for that phase.
Upstream-dock display routing, other ports and other displays still need
separate hardware coverage.

The next desk with Dell permits the first meaningful check of that
monitor's old failure on the corrected transport base. Additional ports,
mode changes, sleep/removal and dock topologies are separate functional
coverage, not repeated long idle stability runs.

The userspace proposal is unapplied and uninstalled. Full native-backend
compilation, 21 isolated actual-code tests, sanitizer runs and regression
controls pass; this does not exercise the complete compositor and kernel.
The installed desktop remains unchanged. A connected-host75 RTC wake also passed with full camera recovery after
a short acquisition delay. The earlier clock fixture passed
45 ARM64 KUnit cases with a failing pre-fix control and is still separate
from the native image. Preserve macOS guards and all consumed receipts.
No PR until the owner confirms.


The userspace finding is based on the exact installed release: the
[Mutter50.7 connector property definitions](https://gitlab.gnome.org/GNOME/mutter/-/blob/50.7/src/backends/native/meta-kms-connector-private.h)
and [atomic modeset implementation](https://gitlab.gnome.org/GNOME/mutter/-/blob/50.7/src/backends/native/meta-kms-impl-device-atomic.c).
The private review also checks the matching Fedora source package.
This is a separate compositor recovery gap; it does not justify a kernel
property override or a transport-name workaround.
