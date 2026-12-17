# T6041 USB4 DP tunnel: findings from the Linux side (For LLMs)

Written with LLM assistance. Sources: live probing on the j614c under Linux
(thunderbolt debugfs, kernel logs), GPL kernel source, and register values
from the m1n1 hypervisor traces in `linux-findings-from-hv.md`. No Apple
binaries were examined.

Setup: j614c running 7.3.0-544 plus the optional-PDF fix and the PCIe
tunnel DT (`7.3.0-tbpcie+`). OWC Thunderbolt 3 Dock with a Dell U4021QW
(TB3, Titan Ridge) daisy-chained behind it, plugged into a left port. The
CM pairs host DP IN **0:5** with the Dell's DP OUT **101:10**.

## What fails

The CM activates the tunnel (video plus AUX TX and RX paths), then polls
`DP_COMMON_CAP.DPRX_DONE` (bit 31) on 0:5. The bit never sets, and after
`TB_DPRX_TIMEOUT` (12 s) it tears the tunnel down with "DPRX negotiation
failed".

## DP adapter registers while the tunnel is up (thunderbolt debugfs)

DP IN 0:5 with bandwidth allocation mode on (the default):

| reg | value | meaning |
|---|---|---|
| ADP_DP_CS_0 | 0xc0090400 | VE and AE set, video HopID 9 |
| ADP_DP_CS_2 | 0x901021c2 | **HPD=1**, CMMS=1, group 1, estimated BW 36 Gb/s |
| DP_LOCAL_CAP | 0x15c72335 | |
| DP_REMOTE_CAP | 0x0840a334 | the Dell's caps arrived |
| DP_COMMON_CAP | 0x08402334 | HBR3 x4, LTTPR_NS, **DPRX_DONE=0** |

Booting with `thunderbolt.bw_alloc_mode=0 thunderbolt.dprx_timeout=-1`
gives `ADP_DP_CS_2 = 0x00000040` (HPD only, CMMS off), the same
`DP_COMMON_CAP`, and **DPRX_DONE still 0**, indefinitely. So bandwidth
allocation mode is not the cause.

DP OUT 101:10: `CS_2 = 0x000fff40` (HPD=1), `REMOTE_CAP = 0x15c72335` (the
host's caps arrived).

## Interpretation

The CM side of the tunnel is complete: HPD is seen at both ends and the
capability exchange is done. DPRX_DONE seems to need a DP source (DPTX)
reading the sink's capabilities over AUX through the DP IN adapter. The
tunnel.c comment on TB_DPRX_TIMEOUT implies the same for i915. On Linux,
no DCP ever does AUX on a tunnel:

- The DCP driver says "Firmware starts AUX discovery/training only after
  HPD is asserted". It reaches dptxport_connect (EPIC call 11),
  request_display and set_hpd only from the Type-C DP alt-mode
  `oob_hotplug` path.
- That path calls `phy_set_mode_ext(PHY_MODE_DP)`, which would take the ATC
  PHY out of USB4 mode. The macOS trace shows no mode switch, so a tunnel
  needs its own path.
- "Failed to get dp-phy: -517" at boot is only a probe deferral. All
  external DCPs bind later: dcpext1 602e00000 targets ATC0 (phy 0),
  dcpext2 606e00000 targets ATC1.

## Crossbar

`apple_dpxbar_set_t602x` used to ignore the mux index, always programming
the DPPHY select fields and bit 8. Commit "mux: apple-display-crossbar:
Route t602x outputs by mux index" on this branch fixes that, using the
traced DPIN0 sequence. It is untested, because nothing selects a DPIN
output yet. The j614c DT still gives each dcpext mux index 0 (dpphy).

## Open questions for the macOS traces

1. The `connectTo` (call 11) arguments macOS gives DCPEXT0 for a tunnel:
   the target word (core/atc/die/connected) and the second word. Linux
   sends 0; a driver comment says 0x100 was "seen under some conditions".
2. Whether DPRX_DONE on 0:5 sets before or after DCPEXT0's setHPD and
   AUX activity.
3. Any ACIO, NHI or DP IN adapter write between HPD and DPRX_DONE that
   Linux does not make.
