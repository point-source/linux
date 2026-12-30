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

The first connected-driver s2idle test completed about18.7seconds of actual
sleep. Both displays and72Hz RGB10/PQ metadata returned. The full eight-second
camera recording shows wallpaper for the final6.34seconds, with no decoded
dark frame after the first visible image. Both initial KMS modesets returned
success. The saved HBR3 four-lane idle budget survived shutdown/resume, and
provider/clock ensure succeeded without another physical clock preparation.

The overall dock resume test FAILED. Both xHCI controllers logged failed PCI
power transitions and post-resume/async error-19. Exact source inspection
identifies an all-ones USB status-register read, causing an immediate
-ENODEV return and marking the USB controllers dead. Their PCI registrations,
BARs and driver symlinks remained present, which does not prove functional
resume. System suspend counters and supervisor exit0 do not override this
failure. No recovery action has been taken as of this checkpoint.

The first failed PCI power transition precedes the logged NHI restart. The
resume dependency and tunnel-restoration phase are under review; this timing
is a causal lead, not yet proof of a specific fix. The RTC alarm is empty,
observers closed normally with zero trace loss, camera settings restored,
and the seven Apple read-only guards still pass. There was no DART fault or
disabling event. Native interrupt delivery and idle power remain production
work. This trial uses standard polling as a functional comparison; the
isolated per-host polling draft is not part of this kernel.

No PR. macOS is untouched. Other physical ports, upstream-dock display routing
and Dell still require their own hardware coverage.
