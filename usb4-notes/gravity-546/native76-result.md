# For Humans: native76 physical validation

Native76 booted on the T6041 test machine. The one-boot transaction restored
both original Linux boot bundles and retired the temporary entry. The stock
default, retained rollback files and seven Apple read-only guards passed.

The automatic direct-LG attachment passed the guarded source/clock sequence:
one HBR3 four-lane physical clock preparation, a matching current claim,
HPD only after clock readiness, and an idempotent accepted zero-lane callback.
The native 384-byte EDID has three valid checksums. The first selected mode
was 5120 by 2160 at approximately 72 Hz with 10-bit RGB SDR. All 603 paired
display submissions in that capture were accepted. These metadata checks do
not establish pixel correctness or end-to-end sink IRQ service coverage.

The complete initial camera recording shows visible wallpaper only near its
end: first visible at about 5.2 seconds after HPD. The short visible tail is
insufficient for a stability claim. A separate normal desktop HDR modeset
completed successfully; its camera recording shows wallpaper and the LG HDR
badge. Firmware selection reports RGB10, colorimetry 9 and PQ EOTF 2.
The subsequent twelve-second authorization recording retains visible video.
All three cameras exited normally and restored their entry settings.

Normal parent-first LG authorization enumerated seven external PCIe bridge
functions. Every bridge stayed runtime-active with its default policy; no
diagnostic power-policy write or rescan was used. The dedicated host and
upstream bridge now retain roughly a gigabyte of non-prefetchable memory
space, distributed to the downstream hotplug ports. The absent host I/O
aperture still produces I/O-window allocation warnings; this is distinct
from required memory BAR allocation and device-driver operation.

The first downstream OWC power-on and normal authorization automatically
added ten PCI functions, without a rescan or diagnostic PM override. All
four endpoints received their required memory BARs. Both xHCI controllers
and Intel Ethernet bound; USB hubs and devices enumerated. Ethernet linked
at 1 Gb/s and exchanged packets in both directions with zero reported packet
errors. The FireWire function remains unbound because this exact kernel
configuration disables FireWire; its memory resource is assigned. That
optional driver needs separate coverage when enabled. Live HDR was retained
and the observer closed with zero loss; full optical review is separate.

Normal removal/reinsert and connected driver-covered sleep remain pending
on native76. Runtime bridge
idling is intentionally disabled as an interim policy, with an idle-power
cost. Other physical ports, upstream-dock display routing and Dell coverage
are also pending. No claim of production readiness or universal display
compatibility is made. No macOS changes and no PR.
