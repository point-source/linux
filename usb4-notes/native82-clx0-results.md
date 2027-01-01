# Same-image CLx-disabled left-back result

Audience: For LLMs. Experimental Linux observations; no PR or production claim.

Build 82/source `2aa2724df0050b5851e09bf4c35ec9c53f0da6c2` was tested with
`thunderbolt.clx=0` on a new boot. Kernel, modules, firmware and device trees
were unchanged from the preceding default-policy comparison. The one-boot
configuration was restored and retired; rollback images and seven Apple
read-only guards verified. Existing helper services remained inactive.

| Operation on the direct left-back USB4 link | Observed result |
| --- | --- |
| Initial attachment | Source accepted HBR3 x4; asynchronous DP completion; native 384-byte EDID; 5120x2160 at 71.998 Hz, RGB 10-bit SDR; visible output |
| Temporary normal compositor HDR request | Same timing/layout; RGB 10-bit, BT.2020 and PQ; cached HDR metadata and link GOOD; visible output |
| One ordinary power-off/on reconnect on the same boot and port | Automatic 71.998 Hz PQ HDR with native EDID and visible output, without another mode request |

Each action used its own once-only scope and tracing-before-relay gates. All
captures closed with zero process errors, empty trace diagnostics, complete
cleanup and zero reported trace-buffer loss. Original closed camera frames were
reviewed privately; camera framing gaps were retained and are not display-drop
measurements. The internal panel remained active. No saved profile, EDID
override, display-rate parameter or physical timing pulse was changed.

The warm reconnect accepted source rate 8100 Mb/s on four lanes and completed
asynchronous DP setup about 527 ms after activation began. The first observed
external mode was already 72 Hz PQ. The remote USB4 link reported two lanes at
20 Gb/s in each direction. These are different link layers, not interchangeable
bandwidth measurements.

## Causal scope

On the preceding default-CLx boot, the same left-back link exercised the checked
held HiFi-Uni transaction, including the roughly 50.8 ms wait and successful
release before allocation, but never completed the DP receiver handshake.
Default-policy front-left operation, including warm HDR reconnect, succeeded.
The new control changes global CLx/TMU selection and starts with fresh boot
state; it does not isolate physical lane-state behavior from TMU mode. Warm
success narrows a first-attachment-only explanation but is not a controlled
same-boot toggle. Cached CLx zero does not prove physical inherited Enable bits
were cleared. No defect in generic CL1 mask restoration was established by the
admitted USB4 documents.

## Next implementation

Prepare an experimental host-scoped lane constraint separately from the
existing root-TMU-stop behavior. Preserve the original host's two effects,
other hosts, deeper links and enhanced-mode selection. Check inherited CLx and
recovery paths through existing kernel helpers rather than merely skipping
enable or zeroing a cache. Keep it independent of monitor identity. This is a
candidate to test, not a permanent all-domain CLx disable or a completed fix.

An independent generic startup-convergence draft remains separate and
uninstalled so this binary comparison stays valid. Sleep/wake, dock/PCIe,
other monitors and ordinary default power management remain unqualified by this
control. No HDR-badge, color-calibration, long-term stability or conformance
certification is claimed.

Inputs were admitted Gravity/Linux source, the pinned official USB-IF documents
and independent Linux/camera observations. The existing Aurora/provenance hold
remains in force; these results do not rehabilitate excluded material.
