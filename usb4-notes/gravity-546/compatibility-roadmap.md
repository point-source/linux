# For Humans: Gravity USB4 DisplayPort compatibility roadmap

Native77 is the current physical kernel. Direct LG on the tested T6041
front-left port has native EDID, HBR3 four-lane transport, 72 Hz RGB10 SDR,
and normal desktop selection of 72 Hz PQ HDR. The camera visibly confirms
the HDR badge. Attachment already activates the display in the kernel;
the harness observes activation. Coverage remains specific to tested hardware.

| Area | Current evidence | Next step |
| --- | --- | --- |
| Video transport | Corrected fabric timing and guarded clock produce visible native video. Initial image acquisition takes several seconds. | Validate other ports, routers and sinks. |
| Dock arrival/resources | Native77 automatically adds ten dock functions, assigns required memory BARs, and binds two xHCI controllers and Ethernet while retaining HDR. | Removal and clean reinsertion now verified on77; resolve connected-driver resume. |
| Dock removal | Native77 standard polling automatically removes all ten functions; clean reinsertion returns resources, USB/Ethernet and HDR. The original OFF supervisor failed, with independent kernel postflight evidence retained. | Resolve PCIe tunnel/driver wake ordering and scoped production policy; native IRQ delivery remains unresolved. |
| DART faults | Native77 maps the full128KiB apertures; no DART IRQ or disabling event occurred during its dock cycle. Prior Linux trials exercised the extended handler. | Preserve correct mapping; this cycle does not separately exercise fault handling. |
| Retained-link sleep | Native77 stock bridge PM fails dock USB. A real bridge-D0 comparison recovers USB transactions/MSI, Ethernet and video while endpoints still enter D3hot. | Boot checked/installed candidate78 and verify all hierarchy branches plus real postwake data. |
| Idle power | Bridge runtime idling is disabled; the positive system-sleep comparison also retains occupied bridges in D0. | Implement native bridge D3 and hotplug interrupt/wake delivery; the conservative policy and polling have a power cost. |
| Interrupted modeset |73 handles the retained retired-source notification, unwinds and reconnects. | Preserve claim/service lifetime checks in production. |
| Other monitors/topologies | Direct LG is verified; Dell remains unavailable. | Recheck Dell, other physical ports and upstream-dock display routing. |
| HPD service IRQ | Initial acknowledgment and guarded forwarding exist; current captures did not exercise a real sink service event. | Capture actual end-to-end service through normal driver paths. |
| Desktop recovery | Isolated Mutter50.7 draft passed full build,21 actual-code cases, sanitizers and regression controls; uninstalled. | Full compositor event/thread/renderer integration without overriding kernel link status. |
| Production activation | Activation is automatic; private qualification flags and narrow route coverage remain. | Normalize clock phase and qualify dispatch by service/route lifetime. |
| Other features | Tested RGB10 SDR and PQ HDR work. | Generic metadata/capabilities, audio, MST, DSC, more formats and simultaneous external displays. |

Native77 changes only three DART aperture sizes and its private build label.
Its temporary entry uses existing one-second PCIe hotplug polling options.
Historical Linux trials passed removal/reinsert with the larger mapping and
polling. This is a functional control, not proof of the missing IRQ cause.
No polling production default has been selected.

A separate unintegrated per-host polling draft chooses controller mode once.
Its Apple tunneled-host scope includes other SoCs needing validation, and it
retains standard startup delay/interval behavior. An event-triggered standard
status recheck remains a later option requiring lifetime and locking work.

Next: boot checked/installed candidate78, then verify full-hierarchy bridge D0, endpoint
D3hot, real USB/Ethernet data and optical HDR recovery. The source extends the
generic host capability and adds no monitor identity. Native bridge D3/IRQ
delivery and other ports/topologies remain later work. Keep storage unmounted and unwritten.
FireWire is disabled in this configuration; its assigned but unbound function
is not a probe failure. FireWire and storage traffic need separate coverage.

Seven actual PCI-core allocation cases and the earlier45-case clock suite
passed. Preserve native source/image/ABI/module/boot/rollback checks and all
consumed receipts. Repeat long stability runs only when evidence warrants.
Preserve macOS and the working display. No PR until the owner confirms.
