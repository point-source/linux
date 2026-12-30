# Gravity USB4 DisplayPort compatibility roadmap

The current tested private kernel is74. Direct LG on the tested T6041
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
| Desktop recovery metadata | Mutter50.7 source review finds no standard link-status recovery handling. | A source-reviewed userspace draft is prepared but unbuilt; validate it without a blind kernel GOOD reset or transport relabeling. |
| Generic monitor support | Direct LG is verified; Dell is currently unavailable. | Recheck Dell blackouts/lines on the fixed timing base and cover mode, format and capability differences. |
| Dock/data coexistence | Not revalidated on the fixed74 base. | Observe router, cached PCI resources, IRQ, USB and display health during coordinated OWC attachment; then concurrent data traffic. |
| HPD-IRQ | Initial acknowledgment and guarded source/teardown paths exist; recent captures did not exercise end-to-end sink IRQ forwarding. | Capture a real sink service event through normal driver paths. |
| Production integration | Running code still uses private lab integration and explicit controls. | Align the source series with maintainer branches, resolve connector/route identity, remove lab dependencies and enable supported hardware through normal capability paths. |
| Color and optional features | Firmware PQ presets and link-budget filtering work in the tested modes. | Complete generic metadata/format coverage; assess DSC, MST and audio where hardware/firmware support them. |
| Regression checks | Native source/image/ABI/boot/rollback checks pass; focused fixture changes are queued. | Compile and run targeted lifecycle/clock tests, then check the hardware matrix before final cleanup. |

The next physical step is the documented laptop -> LG -> OWC topology.
Keep the LG upstream cable on front-left and physical HDMI disconnected.
The owner should signal readiness first; start continuous camera and a
fresh observer before requesting the actual dock attachment. The prepared
dock1 scope has not run. It reads cached PCI resources and interrupt state,
never bridge bus-number sysfs files or raw registers.

The next desk with Dell permits the first meaningful check of that
monitor's old failure on the corrected transport base. Additional ports,
mode changes, sleep/removal and dock topologies are separate functional
coverage, not repeated long idle stability runs.

The userspace and fixture proposals are unapplied, not compiled or
installed, and must not be described as completed fixes. The running
compositor remains unchanged. Preserve the live display, macOS read-only
guards and all consumed-scope records. No PR until the owner confirms.


The userspace finding is based on the exact installed release: the
[Mutter50.7 connector property definitions](https://gitlab.gnome.org/GNOME/mutter/-/blob/50.7/src/backends/native/meta-kms-connector-private.h)
and [atomic modeset implementation](https://gitlab.gnome.org/GNOME/mutter/-/blob/50.7/src/backends/native/meta-kms-impl-device-atomic.c).
The private review also checks the matching Fedora source package.
This is a separate compositor recovery gap; it does not justify a kernel
property override or a transport-name workaround.
