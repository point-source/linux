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

## Update 2026-12-17: run33/run48 differences tested on Linux

Test tooling: the WIP commits on this branch add `thunderbolt.apple_dp_quirks`
(runtime bitmask, applied on replug) and a DCP sysfs hook
`/sys/devices/platform/soc/<dcp>/dptx_tunnel_test` that sends
validateConnection (cmd 12), connectTo (cmd 11) and requestDisplay on the
dcpdptx-port service (ep 0x2c, interface 1).

Boot args for all results below: `thunderbolt.bw_alloc_mode=0
thunderbolt.dprx_timeout=-1 appledrm.retire_unused=0`. Without
`retire_unused=0`, dispext0 (3a2e00000) is powered down at boot and every
DPTX call fails with -112 (ESHUTDOWN).

| test | what was applied | DPRX_DONE |
|---|---|---|
| quirks 7 | NFC=5 on DP IN (CS_4 0x0b300005), DP OUT CS_3 bit 8 (0x00400105), DP IN CS_3 0x400 pulse | no |
| quirks 15 | as 7, plus no LTTPR_NS in DP IN remote caps | no |
| DCP calls | dispext0: validateConnection (0x2101, 0x8011), connectTo (0x170a2101, 0x8011), requestDisplay, later setHPD(1) | no |

DCP side of the DCP test:
- Both connection calls return 0 and echo the words back.
- requestDisplay returns 0. DCP then calls cmd 26 and ACTIVATE (with
  `dptx_bypass_phy=1`, as on macOS).
- DCP then calls **22 (DEVICE_NOT_RESPONDING)** about every 0.5 s, and
  after setHPD also 24 (DEVICE_NOT_STARTED), 21 and 20
  (INACTIVE_SINK_DETECTED). DCP's AUX requests get no reply.

DP IN REMOTE_CAP still reads 0x0840a334 with quirk bit 3 set. macOS read
0x00c0a334 from DP OUT LOCAL_CAP. Not yet checked whether the Dell's
LOCAL_CAP differs under Linux; `dp-test.sh status` now prints it.

### AUX path hop entries: Linux vs macOS (run33)

| hop | Linux | macOS |
|---|---|---|
| DP IN 0:5 hop 8 -> 0:1 hop 10 (AUX TX, first hop) | credits 0, IFC 0, EFC 1 | 0x8004080a 0x03801201: credits 2, IFC 1, EFC 1 |
| 0:1 hop 9 -> 0:5 hop 8 (AUX RX, last hop) | credits 4, IFC 1, EFC 0 | 0x80082808 0x03801201: credits 4, IFC 1, EFC 1 |
| dock hops | credits 1, last-hop EFC 0 | credits 1 to 7, EFC 1 on every hop |

path.c programs Path Credits Allocated and IFC only for lane adapters and
pre-USB4 routers, because USB4 makes them vendor defined for protocol
adapters. On the Apple host router this leaves the DP IN AUX TX hop with
no credits. That would block AUX from the DP IN side, and it fits both
symptoms: no DPRX_DONE, and DCP reporting DEVICE_NOT_RESPONDING. The
video hop matches macOS (credits 0, IFC 0).

Commit "Apple CIO v2 DP AUX path credit quirks" adds:
- bit 4: DP IN AUX hop gets 2 credits and IFC;
- bit 5: egress FC on the last AUX hop.

**Not tested yet.** Planned runs: quirks 16, 48, 63, then the DCP calls
with quirks 48.

## Update 2026-12-18: AUX credits, ATC PHY writes, lane adapter, Dell direct

All runs: `bw_alloc_mode=0 dprx_timeout=-1 retire_unused=0 iomem=relaxed`.
DPRX_DONE never set; DP_COMMON_CAP stayed 0x08402334 in every run.

| test | result |
|---|---|
| quirks 16 / 48 / 63 (AUX credits, AUX EFC, plus bits 0-3) | DP IN AUX hop 8 now 0x8004080a 0x037ff201 (macOS 0x8004080a 0x03801201; only the counter differs). No DPRX. |
| DCP calls with quirks 48 | same as before: calls return 0, then DCP calls 22 (DEVICE_NOT_RESPONDING), 24, 21, 20 |
| atc1 PHY writes (`phy`) | TX_DP_CTRL0 (core+0x7000) reads 0x002f0001 and returns to that on every replug. Writing the macOS 0x280001 (clears bits 16-18) changes nothing. power+0x14 already reads 0x90. |
| host lane 0:1 ADP_CS_4 (`lane`) | already 0x4b300000 under Linux after plug (the 0x8b300000 read at init is before unlock). Not a difference. |
| everything at once, macOS order (quirks 63, PHY writes, DCP calls 0.2 s later) | no DPRX, DCP still reports DEVICE_NOT_RESPONDING |
| Dell U4021QW plugged directly (single hop 0:5 <-> 1:10, Titan Ridge 8086:15ef), quirks 63 | no DPRX. The OWC dock is ruled out. |

Other observations:
- DP IN REMOTE_CAP reads 0x0840a334 even when Linux writes 0x00c0a334
  (bit 3 set, no LTTPR_NS written). The adapter changes this value
  itself, so it is not a lead. The Dell's DP OUT LOCAL_CAP is 0x00c0a334
  under Linux, as under macOS.
- Dock lane adapters 1:3 and 101:1 get NFC 12 under Linux (0x0780000c),
  14 under macOS. Video only.
- TMU under Linux: host router 0 uni-directional LowRes; routers 1 and 101
  stay bi-directional HiFi. macOS setting unknown.
- ACIO firmware syslog on each plug: video `TX path: src port=15 hopid=9`,
  AUX `TX path: src port=16 hopid=10` and `RX path: queue=2, target
  port=16, hopid=8`. So the firmware sees the AUX path being set up.
  About 0.1 to 0.5 s before every DP activation it also logs 2-3x
  `w_speed_transport.c:398: Timeout for at_rt command response
  expired!!!. register=8`. PCIe tunnels work despite this.

Conclusion: every AP-side write that run33/run48 show before DPRX_DONE
is now reproduced, apart from hop counter indices and the dock hops' AUX
credits (ruled out by the Dell-direct run). The missing step is probably
something the traces do not show yet.

### Requests for the next macOS trace

1. ACIO RTKit mailbox traffic (both directions, endpoint and raw words)
   from plug to DPRX_DONE.
2. ACIO firmware syslog for the same plug, if visible. Does macOS also
   get the at_rt register=8 timeouts? Any DP/AUX messages after the path
   lines?
3. TMU setup: router 0 TMU_RTR_CS, TMU adapter regs on 0:1, routers 1/101.
4. Router operations on route 0 (ROUTER_CS_26 opcode and metadata),
   especially QUERY_DP_RESOURCE / ALLOC_DP_RESOURCE for 0:5.
5. Reads (not only writes) of DP IN 0:5 between AE|VE and DPRX_DONE,
   including any vendor-specific capability.
6. A full dump after DPRX_DONE in the layout of
   `linux-logs/dp-dump-2026-12-18-142614.txt`, for a direct diff.

## Update 2026-12-18 (afternoon): run33 answers A-D tested

Commit "Apple CIO v2 host router quirks from run33" adds apple_dp_quirks
bits 6-10. All ran on replug with the dock chain; DPRX_DONE never set
(DP_COMMON_CAP 0x08402334 every time).

| mask | applied | result |
|---|---|---|
| 64 | A: no QUERY/ALLOC_DP_RESOURCE on router 0 | allocation skipped; no DPRX |
| 192 | + router ops 0x31 (md 0) and 0x32 (md 0x101), zero data | 0x31 -> status 0, md 0x2, data0 0x14 (same as macOS); 0x32 -> status 0, md 0x101; no DPRX |
| 448 | + B: router 0 SWITCH 0x36 0x411 -> 0x415 | write sticks until replug (back to 0x411 after each plug); no DPRX |
| 960 | + D: host router TMU off (interval 0) | "TMU: disabled"; no DPRX |
| 2047 | all of the above, bits 0-5 (CM and AUX quirks), C: no retimer scan | at_rt register=8 timeouts gone (they came from the retimer scan); no DPRX |

Bits 7-9 run at DP tunnel activation (about 1 s after link up), not at
plug as on macOS. The whole USB4 domain is re-initialised on every plug
(host TMU goes off -> LowRes each time), so these run once per plug.

Not tested: lead F (dock/Dell LC SX_CTRL L2C/SLI bits, r101 0x2c0 bit 31,
r101 0x29 USB_DISABLE), rated "probably not DP".

Next: the macOS boot for requests 1 and 2 (ACIO RTKit mailbox traffic and
ACIO firmware syslog, plug to DPRX_DONE).

### Lead F tested (2026-12-18, `dp-test.sh lc`)

Written with debugfs right after plug (about 0.1 s after the DP tunnel
came up), with quirks 0 and with quirks 2047:
r1 0x1a9 = 0x20110160, r1 0x2a9 = 0x60110160, r101 0x1a9 = 0x60110160,
r101 0x2a9 = 0x20000160, r101 0x2c0 = 0x00000002, r101 0x29 = 0x00005e01.

- All writes stuck except r101 0x2c0: it reads back 0x80000002, so bit 31
  is read-only or hardware status.
- The links stayed up (SLI on live links did not retrain them).
- No DPRX_DONE in either run.
- Correction to the run33 answers: the Linux value of r1 0x1a9 is
  0x00010160 (UPSTREAM clear), not 0x40010160.

Leads A-F are all done on Linux. The remaining request is the macOS boot
for the ACIO mailbox and firmware syslog.
