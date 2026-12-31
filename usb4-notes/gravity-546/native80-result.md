# Native80 experimental front-left record

Audience: For LLMs. **WITHHELD:** this experiment used an unverified hardware description. See [provenance hold](provenance-hold.md). It is not a clean-room implementation specification or contribution qualification.

The matching new native80 boot passed its installed-file, rollback, stock-default,
original Linux bundle restoration, helper, profile and seven Apple read-only
checks. The two newly described ports remain unqualified on hardware.

Automatic front-left LG activation exercised one guarded HOST clock operation,
HBR3 four lanes and valid native 384-byte EDID. It selected 5120×2160 at 71.998 Hz
SDR initially. A fresh normal compositor HDR selection completed with kernel
modeset return 0 and unchanged saved profiles. Independent cached DRM mode/HDR
properties confirm 71.998 Hz, active scanout, GOOD link, PQ metadata and BT.2020 RGB.
The recorded monitor HDR badge agrees.

The LG USB4 link reports two 20 Gb/s lanes in each direction. Its PCIe
functions remain unauthorized apart from the owned host root; no additional
PCI authorization was needed for video. The downstream dock stayed off. Native
camera identity and independent USB host were verified. This does not repeat
native79's dock/data/wake qualification on native80.

Offline review decoded all 362 initial images and 241 of 242 HDR records, with
one empty startup payload and no corrupt images. Initial acquisition was 2.858 seconds
after modeset completion, leaving 0.296 seconds visible coverage. HDR reacquisition was
2.936 seconds, with 4.528 seconds visible afterward. No decoded dark return followed acquisition;
maximum spacing was 40.0 ms. Camera settings restored and graph traces closed
without loss. Short 30 fps recordings cannot exclude thin tearing, shorter
interruptions or pixel/color errors. No extra stability soak was run.

An initial Linux PHY-lock warning remains recorded; functional video does not
establish a warning-free or fully optimized transport implementation.

Next is the left-back physical port, with a matching observer ready before cable
movement and ordinary TMU policy retained. Right-port testing must account for
the camera currently using that native USB host. The source-only audio work is
separate. No new reboot or PR is needed for the port trials.
