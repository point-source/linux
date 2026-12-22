# First DP input interrupt on j614c (for humans)

This is a temporary diagnostic for the front-left lab route on build
29. It asks whether the interrupt controller delivers a DP IN 0 event
around display startup. It cannot identify the cause of that event,
measure subsequent events, acknowledge the DP source or recover video.

The lab device tree has no DP input interrupt resource. The diagnostic
checks the board, bound NHI, ring layout and interrupt parent before
constructing a temporary firmware specification for the dedicated input.
It rejects an existing mapping. Use only with the static lab tree and
exclusive control of this route. Do not change the device tree or run
a competing driver during observation. A production driver needs a
described interrupt resource with route and power lifetime management.

Build as an external module against the matching, already built kernel
with `make -C "$KDIR" M="$PWD" W=1 modules`. Loading an external module
sets the out-of-tree taint until reboot, even if signed. This experiment
does not require installing modules, replacing the device tree or
changing any boot file.

The lab harness checks the boot and module, power domains, authorized
route owner, adapter enables, link, PCIe health and services. It supplies
`observe=1` only on a powered, clocked route after the display request
and before software HPD. These checks are external to the module.
Keep the cable and power unchanged. The harness waits for the armed
message before asserting HPD and removes the module after insertion
returns.

Insertion waits for the first event, interruption or a 45 s timeout.
The hard handler immediately masks the line at the interrupt controller.
The module uses no direct register access. It frees the handler before
returning and leaves the source untouched. Do not rearm a potentially
latched source. An immediate delivery may predate the observation.
Compare monotonic timestamps with the actual HPD request and modeset.
A timeout shows only that there was no delivery in this window.

Build and simulated interrupt tests passed before the first hardware
trial. Simulations covered a continuously asserted input, timeout,
cancellation, conflicting mappings and delivery during teardown.
