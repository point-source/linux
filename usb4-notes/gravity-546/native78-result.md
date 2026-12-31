# Native78: default-policy connected-dock wake validated

Running candidate `1e91aeda10e032eb28a871d690009b309a06bf30` extends the
host-scoped conservative bridge power policy. It leaves endpoints under normal
PCI power management and contains no monitor identity, BDF, retry or timing change.
The owner cold-started the installed kernel and returned to the LG desk rather
than relocating to the Dell. Native78 notes, files, rollback, stock GRUB default,
original Linux boot bundles and seven Apple read-only guards were verified.

The verifier was corrected to require the actual prior shutdown receipt rather
than a nonexistent reboot receipt. Original verifier/manifest copies remain
archived locally. No boot receipt was synthesized, and no second reboot occurred.

## Actual functional results

- Direct LG activation exercised the deferred HOST clock boundary exactly once,
  with accepted HBR3 four-lane settings and valid native 384-byte EDID. Normal
  compositor HDR selection completed successfully. Independent cached mode and
  HDR checks establish 5120×2160 at 71.998 Hz, RGB10 selection, BT.2020 and PQ
  metadata. The camera separately shows the monitor's HDR badge.
- Normal LG authorization exposed seven base PCIe functions. A fresh downstream
  dock power-on and standard parent-first authorization automatically added ten
  functions: thirteen bridges overall, two xHCI controllers, Ethernet and the
  configured-but-intentionally-unbound FireWire function. Required memory BARs
  and four standard polling threads were present; HDR remained active.
- One real RTC-driven s2idle transition slept for 18.160 seconds. The kernel
  suspend success count advanced once with no failure. No manual endpoint power
  policy was applied: all seventeen `d3cold_allowed` values stayed at their
  default value of one.
- Named running-BTF observations prove all thirteen bridges, including unused
  siblings, stayed D0 with `bridge_d3=0` and `skip_bus_pm=1`. The three configured
  USB/Ethernet endpoints still entered normal D3hot. Their noirq resume callbacks
  returned zero in D0, and both xHCI resume callbacks succeeded.
- The same pinned non-root USB devices completed one standard 18-byte device
  descriptor transaction per controller both before and after sleep, each with
  CPU-column MSI progress. Ethernet separately passed three gateway requests,
  RX/TX and MSI progress without new packet errors before and after sleep.
- The full hierarchy, assigned resources and USB identities survived. No new
  controller, PCI PM, disabled-IRQ or resume error was found. The own RTC alarm
  was empty afterward. Both observers closed normally with no trace loss.

Continuous offline decoding of the dock-insertion recording found wallpaper
throughout its approximately twenty seconds. The wake recording acquired picture
3.025 seconds after the normal display-wake request, then retained visible picture
for 13.555 seconds without a decoded blackout. Cameras exited normally and
restored their settings. Thirty-fps capture and missing-payload gaps up to112ms
cannot exclude thin tearing or shorter interruptions. Optical visibility is
separate from the DRM/HDR and real peripheral-data evidence above.

## Limits and next work

This closes the immediate native78 full-hierarchy/default-policy wake experiment
on this T6041 LG-plus-dock setup. It is not a universal compatibility result.
The conservative bridge-D0 policy and global one-second hotplug polling still
have power costs. Native bridge D3 and interrupt/wake delivery remain unresolved.
Actual sink-service IRQ forwarding was not exercised by this attachment.

Normal postwake removal/reinsertion subsequently passed automatic17→7→17
enumeration with base resources/default policies and HDR preserved. Fresh USB
descriptor/MSI transactions and all three Ethernet gateway replies/RXTX/MSI
also passed after reinsertion. Twelve-second OFF and twenty-second ON recordings
retain visible picture within decoded-image coverage; both observers/cameras
closed normally without trace loss and restored settings.

Next is the [host-scoped polling candidate](native79-candidate.md). Other ports, upstream-dock display routing,
Dell and other sinks, audio, MST, DSC and concurrent external displays still need
implementation or qualification. No additional stability soak is justified solely
by the short initial acquisition capture. No PR was opened; macOS remained protected.

Two preliminary cable-observer harness failures are preserved privately and are
not counted as complete attachment evidence. They issued no relay action; the
successful automatic first-clock, HDR, dock and wake observations are independent.
