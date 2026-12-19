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

## Update 2026-12-18 (evening): run49 leads, independent review, AUX hop counters

### run49 leads (no DPRX_DONE in any)

- `thunderbolt_apple.cable_info_or=0x4`: router 0 SWITCH 0x36 becomes
  0x415 before lane init. ACIO firmware logs `Lane init parmas = 0x00000415`,
  same as macOS.
- Bit 11 (host TMU interval 0 + TMU_ADP_CS_6 DTS pulse per link): firmware
  logs `TMU CONFIGURED: is_master=1, mode=1, time_sync_interval=0`.
- Bit 12 (macOS AUX credits): AUX hop entries now match run33 word for word.
- `xpwr`: the atc1 crossbar is powered and its 0x30 source-select already
  reads 0 while the tunnel is up. (A raw read with the chain unplugged
  causes an SError panic: ATC power domains are off then. `dp-test.sh`
  now refuses unless the crossbar device is runtime-active.)

### Independent review (dp-tunnel-independent-review.md)

- Correction: `3a2e00000.dcp` is the HDMI DCP (connector-type HDMI-A,
  no typec-connector), not the macOS DCPEXT0 equivalent. It answers
  GET_SUPPORTS_HPD = 0. The DCP the DT wires to the atc1 crossbar is
  `606e00000.dcp` (`apple,typec-connector`, mux@38b24c000, dptx-phy 1).
  `dp-test.sh dcp` now defaults to it.
- The DCP trigger fired before the DP IN adapter was activated. It now
  waits for DP IN CS_0 AE|VE (0xc0000000).
- New bit 13: hop counters on every AUX hop (debugfs `portN/counters`).

### AUX hop counters (bit 13; log linux-logs/dp-test-2026-12-18_16-counters.log)

Three runs: `cm 8192`; `dcp` on 606e00000 with quirks 8192; `dcp` on
606e00000 with quirks 16383 and cable_info_or 0x4. All runs, all hops:

| hop (ingress adapter) | direction | counter dword 3 |
|---|---|---|
| 0:5 (DP IN) | TX | 4 |
| 0:1 | RX | 4 |
| 1:3 | TX | 4 |
| 1:1 | RX | 4 |
| 101:1 | TX | 4 |
| 101:10 (DP OUT) | RX | 4 |

With 606e00000 the DCP behaves as on macOS up to setHPD:
GET_SUPPORTS_HPD = 1, GET_MAX_LANE_COUNT = 4, ACTIVATE called (handled
with dptx_bypass_phy). After setHPD it reports DEVICE_NOT_RESPONDING (22)
about 10 times, then 24, 21, 20. The DP IN ingress count stays at 4 the
whole time, the same as the run with no DCP calls.

Reading:
- The tunnel AUX path works end to end in both directions. The 4 packets
  each way are most likely adapter-generated (DP IN/OUT handshake).
- No DCP DPTX AUX transaction ever enters the DP IN adapter. DPRX_DONE
  needs the DPTX's DPCD 0x0-0x3 read to pass through DP IN (USB4 DP CTS
  10.4.6), so it cannot set.
- The fault is inside the SoC between DCP DPTX and ACIO DP IN, not in the
  CM, tunnel, credits, TMU or lane setup. All quirk bits 0-12 can be
  ruled out as the missing step.

Candidates: the ATC1 AUX block (core +0x16000 AUX_TOP_CTRL, +0x16400
AUX_SHM_PWR, lpdptx AUX_CONTROL 0x4000 in atc.c alt-mode paths) not
enabled or not switched to the USB4 DP IN; something the AP does in its
reply to the DCP ACTIVATE callback (Linux bypasses it); DCP-internal
routing not visible to the hypervisor. None of the run33/48/49 traces
covered these.

### Requests for the next macOS trace

1. Every atc1 / atc-phy1 ADT register range unfiltered (core AUX region
   +0x16000..+0x16fff, any lpdptx/dptx range, dpxbar 0x38b24c000), plus
   PMGR, clock and reset writes, from plug to DPRX_DONE. Mark writes made
   around the DCP ACTIVATE callback and connectTo/requestDisplay.
2. Which DCP (ADT node, MMIO base) macOS uses for the left port.
3. The AP's full reply to DCP ACTIVATE (cmd 0, ep 0x2c intf 1), and any
   AP->DCP calls on ep 0x2a/0x24 between connectTo and DPRX_DONE.

## Update 2026-12-18 (night): DPRX_DONE on Linux (run50 atc1-dpin0)

run50 showed the macOS AP touching `atc1-dpin0` (ADT `/arm-io/atc1-dpin0`,
0x389e50000, `atc-dpin`, transport-tunneled = 1), which Linux never maps.
`dp-test.sh dcp` with `DPIN=1` replays it from user space (/dev/mem):
about 0.1 s after DP IN AE|VE, write +0x8 = 0x3, read +0x4 and +0x0 and
write the same values back; just before the DCP calls, read +0xc (1),
write 0, read +0x10.

Result (quirks 8192, i.e. only AUX hop counters; build-dp6; log
linux-logs/dp-test-2026-12-18_1638-dpin.log):

| DCP | DP_COMMON_CAP | DP IN LOCAL | AUX counters 0:5 / 0:1 |
|---|---|---|---|
| 3a2e00000 (dcpext0, HPD support answered 0) | **0xaa402334** (= macOS) | 0x33c72335 | 0xa2 / 0x70 |
| 606e00000 (dcpext2), next plug | 0x88402334 | 0x15c72335 | 0x0d / 0x0d |

- DPRX_DONE sets right after the DCP connect calls. The DCP's AUX now
  enters the DP IN adapter (counters 4 -> 0xa2).
- dpin0 before the writes: +0 = 0x5, +4 = 0x1, +8 = 0, +c = 0x1,
  +10 = 0x1. After writing +0/+4 back: +0 = 0x4, +4 = 0. So +0/+4 are
  write-1-to-clear status bits, which is why macOS writes back what it
  read. +8 = 0x3 is the enable.
- The 606e00000 result is not clean: 3a2e00000 was still retrying AUX
  (call 22) during that plug, so its DPRX may come from dcpext0.
- macOS drives this tunnel from dcpext0 (0x3a2e00000), as run48/run50
  say. The review's "606e00000" correction was wrong. In the Linux DT,
  dcpext0 is described as the HDMI DCP (atcphy3, HDMI-A), which is why
  it looked like one.
- GET_SUPPORTS_HPD = 0 did not stop DPRX_DONE. The `dptx_hpd_support`
  parameter (new commit) lets that be matched to macOS (1) anyway.

Next on Linux: from a clean boot, run dcpext0 alone and check that setHPD
brings up a mode; then move the dpin0 writes into the kernel (at DP
tunnel activation) and describe atc1-dpin0 and the dcpext0 tunnel
routing in the DT so the normal DRM hotplug path can drive the display.
