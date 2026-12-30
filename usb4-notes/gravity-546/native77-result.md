# For Humans: native77 physical validation

Native77 booted with three reviewed DART aperture corrections and existing
one-second PCIe hotplug polling options. Both original Linux boot bundles
were restored automatically and the temporary entry retired. Stock default,
retained rollback files and all seven Apple read-only guards passed.
Other kernel bodies are unchanged from native76.

Automatic direct-LG attachment passed the guarded source/clock sequence:
one HBR3 four-lane clock preparation, matched current claim, HPD after clock
readiness and an idempotent zero-lane callback. The 384-byte native EDID has
three valid checksums; all 598 captured paired submissions were accepted.
The first selected mode was 5120 by 2160 at approximately72Hz RGB10 SDR.

The complete initial camera clip shows wallpaper about5.13seconds after HPD,
with a short visible tail. A separate normal HDR modeset returned success
and visibly produced the LG HDR badge. Firmware selection reports RGB10,
colorimetry9 and PQ EOTF2. The authorization recording retains visible video
for approximately11.85seconds after exposure settles; empty camera payloads
are recorded separately from black frames. All cameras restored settings.

Normal LG authorization produced seven bridge functions with the default
active policy. Three real hotplug polling threads are live. The front-left
DART fault IRQ has zero events at this baseline. Hardware descriptions
expose128KiB for all three CIO DART instances.

Dock insertion automatically added ten PCI functions and assigned all required
memory BARs. Both xHCI controllers and Ethernet bound. Normal power-off then
triggered the standard polling handler: the last bus release was568ms after
the first USB disconnect, with approximately115ms in slot handling. All ten
functions disappeared without a rescan, manual PCI removal or PM override;
the seven original bridges and HDR remained intact.

The OFF test supervisor failed after the control confirmation timed out. Its
recorder reached its deadline with zero loss, and its completion marker was
never created. A separate root-owned read-only postflight verified the kernel
removal, unchanged base resources and current dock power state. The complete
twelve-second camera recording shows continued wallpaper and restore messages;
the parent camera exit status was not retained. These limits remain explicit.

A fresh reinsertion test completed normally in a bounded user service. The
ten functions returned, assigned BARs and configured drivers passed again,
and Ethernet linked and exchanged packets with zero reported packet errors.
Its recorder closed normally with zero loss and camera settings restored.
Four polling threads are live with the dock attached. DART IRQ counts remained
zero throughout the cycle, with no disabling or nobody-cared messages. The
fault handler was not exercised, so this cycle is not separate proof of its
error-handling behavior.

The first connected-driver sleep failed despite recovered video. Both xHCI
controllers reported inaccessible PCI configuration and resume error -19;
the USB driver saw an all-ones status read and marked the controllers dead.
PCI registrations and driver symlinks remained present. A complete late
normal driver reprobe also failed on the first controller. The second
controller was left alone.

A normal dock power-off removed the ten functions while retaining LG video.
Fresh normal power-on/authorization returned the hierarchy. The recovery
harness stopped on a route-output parsing assumption after the actual ON;
a separate root-owned current-health receipt preserves that failure while
proving real USB descriptor transactions and MSI progress on both controllers,
Ethernet packet/IRQ traffic, HDR metadata and all guards. No completion marker
was fabricated and no power action was repeated.

A source-qualified policy comparison then completed 18.79 seconds of actual
suspend-to-idle. Standard per-device policy kept the eight occupied-path
bridges in D0, proved by device-identified callback observations. The three
configured endpoints still entered normal D3hot. Both xHCI PCI power-ups
succeeded before NHI restart, then both USB resume callbacks returned zero.
This establishes working config access with retained bridges without moving
NHI ahead of PCI noirq restore.

The same pinned USB devices completed real 18-byte standard descriptor reads
with MSI progress after wake. Ethernet separately passed three requests
through its existing gateway with RX/TX and MSI progress and no new packet
errors. All 17 PCI functions/resources and USB descendants remained; no new
controller/PM errors or DART fault/disabling events occurred. The four
temporary policies were restored and the owned RTC alarm was empty.

Both displays recovered with 72 Hz RGB10/PQ/GOOD metadata. The complete
16-second postwake clip shows wallpaper about 2.95 seconds after the normal
wake request, then 13.62 seconds visible with no decoded dark frame after
acquisition. Ten empty payloads are missing evidence. This finite 30 fps clip
cannot exclude subframe tearing or interruptions between frames. Camera
exit/restoration and zero-loss normal recorder closure passed.

The result supports candidate78's conservative host bridge-D3 policy. Native
bridge D3 recovery and native hotplug interrupt delivery remain open; this
kernel still uses standard polling. The candidate retains normal endpoint
PM and needs its own boot/full-hierarchy validation, including unused branches.
Other ports, upstream-dock display routing and Dell need separate coverage.
No PR. macOS is untouched.
