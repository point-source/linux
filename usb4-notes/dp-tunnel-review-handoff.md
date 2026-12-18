# T6041 USB4 DP tunnel: review handoff (For LLMs)

Written with LLM assistance, 2026-12-18, for an independent reviewer. The
goal of the review is to find what we have missed. Read the "Rules" section
first, then "Current state". Everything referenced lives on
`point-source/linux`, branch `usb4/t6041-pcie-tunnel`, under `usb4-notes/`,
unless a path says otherwise.

## Rules (Gravity Linux contributor policy, non-negotiable)

- Clean room. Never look at Apple binaries, disassembly or decompilation,
  DCP/ACIO firmware included. Allowed sources: m1n1 hypervisor register,
  mailbox and log traces of macOS; live probing under Linux; GPL source;
  public specs (USB4, DisplayPort, Thunderbolt docs).
- Commits carry `Assisted-By: LLM`. An LLM cannot sign the DCO; the human
  adds Signed-off-by.
- Documentation is labelled "For Humans" or "For LLMs".
- Never boot a kernel built from the public branch on this j614c (the
  internal keyboard and trackpad die). Test kernels are built from the
  7.3.0-544 SRPM tree (`~/src/linux-544` on the test machine) plus the
  patches below, release `7.3.0-tbpcie+`.
- Root commands are run by the human; the agent cannot sudo.

## Goal

DisplayPort over a USB4/Thunderbolt tunnel on a MacBook Pro j614c (T6041,
M4 Max) under Linux. PCIe tunnelling already works (see below). The DP
tunnel is set up by the Linux software connection manager (CM), but the
host router's DP IN adapter never reports DPRX_DONE, so no display.

## Hardware and topology

- Host: j614c, T6041. Left ports are atc0/acio0 and atc1/acio1; tests use
  the left port on **atc1 / acio1**, USB4 domain 0 in Linux, NHI
  `389f00000.nhi`, ACIO `389ac0000.cio`.
- Chain: OWC Thunderbolt 3 Dock (Titan Ridge, route 1) -> Dell U4021QW
  (TB3, Titan Ridge 8086:15ef, route 0x101).
- Tunnel: host DP IN **0:5** -> Dell DP OUT **101:10**. With the Dell
  plugged in directly: 0:5 -> 1:10.
- Paths (Linux): video hop 9; AUX TX 0:5 hop 8 -> ... -> DP OUT hop 8;
  AUX RX DP OUT hop 8 -> ... -> 0:5 hop 8. The ACIO firmware logs them as
  `TX path: src port=15 hopid=9` (video), `TX path: src port=16 hopid=10`
  and `RX path: queue=2 target port=16 hopid=8` (AUX). Port 13 is PCIe.
- Display side (Linux): DCP instances 402e00000 (internal), 3a2e00000
  (Linux calls it dispext0; it also drives the HDMI port), 602e00000,
  606e00000, 306e00000. The DCP DPTX port service is `dcpdptx-port-epic`,
  endpoint 0x2c, interface 1. The atc1 display crossbar is
  `mux@38b24c000`; atc1 PHY is `phy@38b000000` (core) /
  `0x38b200000` (power).

## What works (no driver changes beyond the DT patch)

- PCIe tunnels on both left ports, after hotplug and when booted with the
  dock attached. Ethernet and USB through the dock verified with
  checksummed transfers. No DART faults or AER errors.
- Host DROM tunables are copied by the bootloader.
- The DP tunnel *infrastructure*: Linux finds DP IN 0:5 and DP OUT 101:10,
  builds video and AUX paths, does the CM handshake (CMHS) with the Dell's
  DP OUT, exchanges caps, and HPD shows on both ends.

## The symptom, precisely

- DP IN 0:5 `DP_COMMON_CAP` (cap offset 7) stays **0x08402334**. Under
  macOS (run33, run49) it reads 0x08402334 first, then **0xaa402334**
  0.58-0.71 s after DP IN AE|VE (bit 31 DPRX_DONE, plus bits 29 and 25;
  bit 27 LTTPR_NS clears).
- Linux tears the tunnel down after `TB_DPRX_TIMEOUT` (12 s) unless booted
  with `thunderbolt.dprx_timeout=-1`.
- When DCP is told to connect (see DCP test below), DCP's DPTX calls back
  `DEVICE_NOT_RESPONDING` (call 22) about every 0.5 s, then after setHPD
  also 24 (DEVICE_NOT_STARTED), 21, 20 (INACTIVE_SINK_DETECTED). Our
  reading: DCP's AUX requests get no reply.
- Same failure with the Dell connected directly (single hop), so the OWC
  dock is not the cause.

## Strategy so far

1. Get macOS traces of the same plug (m1n1 HV, done by a separate "trace
   agent"): run25 (atc0 register writes), run33 (USB4 config space via NHI
   ring 0 + selected atc1 MMIO), run48 (DCP DPTX EPIC calls), run49 (ACIO
   RTKit mailbox and firmware syslog).
2. Diff everything macOS does before DPRX_DONE against Linux, and
   reproduce each difference on Linux as a runtime toggle
   (`thunderbolt.apple_dp_quirks` bitmask, applied on replug), so tests
   need no reboot.
3. Test cheapest first, one change at a time, then all together.

Result: every difference the traces show before DPRX_DONE has been
reproduced, alone and combined, and DPRX_DONE still never sets. That is why
we want a fresh pair of eyes on the approach and the assumptions.

## Everything tried (all: no DPRX_DONE)

Boot args used for the DP tests: `thunderbolt.bw_alloc_mode=0
thunderbolt.dprx_timeout=-1 appledrm.retire_unused=0 iomem=relaxed`
(plus dyndbg for thunderbolt and pcie_apple).

| # | change (where) | how verified |
|---|---|---|
| 1 | Bandwidth allocation mode off | DP IN CS_2 = 0x40, CMMS never set |
| 2 | bit 0: DP IN ADP_CS_4 NFC buffers = 5 (macOS 0x0b300005) | register readback |
| 3 | bit 1: DP OUT ADP_DP_CS_3 bit 8 before DP OUT enable | readback 0x00400105 |
| 4 | bit 2: DP IN ADP_DP_CS_3 0x400 then 0 after both enabled | log |
| 5 | bit 3: no LTTPR_NS in DP IN REMOTE_CAP (raw copy of DP OUT LOCAL_CAP 0x00c0a334) | write confirmed in log; adapter still reads back 0x0840a334 (hardware alters it) |
| 6 | bit 4: DP IN AUX hop credits 2 + IFC (USB4 "vendor defined" fields path.c leaves 0) | hop 0x8004080a matches macOS |
| 7 | bit 5: egress FC on last AUX hop | hop dump |
| 8 | bit 12: macOS AUX credits on all hops (DP OUT first RX hop 7, middle hops 2) | hop dump identical to run33 |
| 9 | bit 6: no QUERY/ALLOC_DP_RESOURCE on host router (macOS never sends 0x10-0x12) | log |
| 10 | bit 7: router ops 0x31 (md 0), 0x32 (md 0x101) | replies match macOS (md 0x2, data0 0x14) |
| 11 | cable info word (r0 SWITCH 0x36, Apple VSE) 0x415 instead of 0x411 via `thunderbolt_apple.cable_info_or=0x4`, written before lane init | ACIO fw logs `Lane init parmas = 0x00000415` |
| 12 | bit 11: host TMU interval 0 + TMU_ADP_CS_6 DTS pulse per link in macOS order | ACIO fw logs `TMU CONFIGURED: is_master=1, mode=1, time_sync_interval=0` |
| 13 | bit 9: host router TMU off at DP activation | log |
| 14 | bit 10: no retimer scan | ACIO fw `at_rt register=8` timeouts gone |
| 15 | host lane 0:1 ADP_CS_4 | already 0x4b300000 under Linux, same as macOS |
| 16 | lead F: dock/Dell LC SX_CTRL (SLI, L2C), Dell 0x29 USB_DISABLE clear, Dell 0x2c0 bit 31 | debugfs writes stick (0x2c0 bit 31 is read-only) |
| 17 | atc1 PHY core+0x7000 (TX_DP_CTRL0) = 0x280001, power+0x14 = 0x90 x4 | via /dev/mem; 0x7000 reverts to 0x2f0001 on replug |
| 18 | atc1 dpxbar+0x30 = 0 (x2) with the crossbar runtime-PM active | already 0 |
| 19 | DCP calls on 3a2e00000: validateConnection(0x2101, 0x8011), connectTo(0x170a2101, 0x8011), requestDisplay, later setHPD(1), with `appledrm.dptx_bypass_phy=1` | calls return 0 and echo the words; DCP then calls cmd 26, ACTIVATE, then DEVICE_NOT_RESPONDING |
| 20 | All of the above at once, in macOS order (CM quirks, PHY writes, DCP calls 0.2 s after enable) | no DPRX |
| 21 | Dell connected directly, everything on | no DPRX |

## Ruled out (with reasons)

- OWC dock: Dell-direct fails the same way.
- dp-phy -517 at boot: probe deferral only.
- Crossbar routing / power: macOS gets DPRX_DONE with the crossbar unrouted
  (run33); in USB4 mode the ATC PHY driver already holds all atc1 power
  domains (phymxwrap, common_dp, ...) on.
- ACIO mailbox commands: run49 shows no mailbox traffic at all between
  AE|VE and DPRX_DONE, and no application endpoint traffic ever (only
  management, ep 1 SRAM address exchange, syslog).
- TMU, lane init params, router ops, DP resource ops, retimer scan: all
  matched and confirmed by the firmware's own log.

## Unexplained observations (good places to look)

1. **DP OUT 101:10 ADP_DP_CS_3 bit 22.** Reads 0x00400005 at activation,
   drops to 0x00000005 (or 0x105 with bit 1 of the quirks) within ~10 s
   under Linux, every time. macOS reads 0x00400005 and writes 0x00400105;
   whether bit 22 stays set later under macOS is not in the traces. Linux
   tb_regs.h does not name bit 22. Could be a status the Titan Ridge DP OUT
   clears when AUX traffic times out or never arrives.
2. **DP IN REMOTE_CAP** reads 0x0840a334 whatever Linux writes (0x00c0a334
   written, raw). macOS's readback of this register is not traced.
3. **CL0 error_recovery**: macOS firmware logs `error_recovery=1` on both
   lanes when entering CL0; Linux logs 0.
4. **DPRX_DONE semantics.** Who performs the DPRX capability read on this
   hardware? run33 shows DPRX_DONE with no DCP capture and the crossbar
   unrouted, which suggests the DP IN adapter (or ACIO) reads the sink
   itself. run48 shows DCP's validateConnection/connectTo/requestDisplay and
   its ACTIVATE callback ~0.2 s *before* DPRX_DONE, which suggests DCP's
   DPTX does the AUX read and the adapter snoops it. Linux's DCP test sent
   the same calls and DCP's AUX got no reply. Which model is right decides
   where the missing step is.
5. **DCP identity.** Linux assumes macOS "DCPEXT0" is 3a2e00000, which
   Linux also uses for HDMI (target phy 3). Not verified against the ADT;
   requested from the trace agent. If wrong, test 19 hit the wrong engine.
6. **Unhandled DCP callbacks.** Linux's dptxep acks calls 20-26 generically.
   run48 shows macOS answering cmd 26 with 0, GET_SUPPORTS_HPD 1,
   GET_MAX_LANE_COUNT 4, and GET_MAX_LINK_RATE 0x82 (not a plain DP rate
   code). Linux's replies to these may differ.
7. **Partial MMIO coverage.** run33 traced only atc-phy1 ADT reg indices 2,
   5, 7, 8, 14, 39 (plus acio1 0/4 and dpxbar). Any AUX / DP-input block
   macOS programs outside those ranges would be invisible. Requested.
8. DCP's own MMIO is never trapped by the HV, so anything DCP firmware
   programs by itself (e.g. its AUX engine routing) is invisible by design.

## Open requests to the trace agent

- Unfiltered MMIO trace of every atc1 / atc-phy1 ADT range, the whole atc1
  dpxbar, and PMGR power-state writes, plug -> DPRX_DONE, with ADT names
  and addresses.
- ADT node and address of macOS DCPEXT0 (and the other dcpext instances).

## Where things are

Fork branch `usb4/t6041-pcie-tunnel` (`usb4-notes/`):
- `README-target.md`: PCIe tunnel target notes (DT patch, test plan).
- `linux-findings-from-hv.md`: hypervisor findings for PCIe (items 1-3).
- `dp-tunnel-macos-trace-run33.md`: macOS CM sequence for the DP tunnel,
  atc1 MMIO, decoded paths.
- `dcp-dptx-macos-trace-run48.md`, `run48-epicep2c-decoded.txt`: DCP DPTX
  EPIC calls under macOS.
- `dp-run33-answers-2026-12-18.md`, `dp-run33-vs-linux-dump.txt`: leads
  A-F and the register diff against the Linux dump.
- `acio-fw-macos-trace-run49.md`, `run49-acio1-fw-syslog.txt`,
  `run49-asc-mailbox.txt`: ACIO mailbox and firmware syslog under macOS.
- `dp-tunnel-linux-findings.md`: running log of Linux-side results (most
  detailed record of each test).
- `linux-logs/`: Linux config-space dump with the tunnel up
  (`dp-dump-2026-12-18-142614.txt`, thunderbolt debugfs format), test
  logs, ACIO firmware syslog from Linux.
- `tools/`: `dp-test.sh` (test driver; modes cm, dcp, phy, lane, lc, xpwr,
  xbar, status), `dp-dump.sh`, `mmio32.c`.
- This file: `dp-tunnel-review-handoff.md`.

Kernel commits (all WIP, not for upstream as they stand), on the fork:
- DT: "arm64: dts: apple: t6041: Describe the USB4 PCIe tunnels".
- "mux: apple-display-crossbar: Route t602x outputs by mux index".
- "thunderbolt: tunnel: Runtime quirks for Apple CIO v2 DP tunnels"
  (bits 0-3).
- "drm/apple: dptxep: sysfs hook to send DPTX tunnel connect calls"
  (`/sys/devices/platform/soc/<dcp>/dptx_tunnel_test`).
- "thunderbolt: tunnel: Apple CIO v2 DP AUX path credit quirks" (bits 4-5,
  `tb_path.program_adapter_hops`).
- "thunderbolt: Apple CIO v2 host router quirks from run33" (bits 6-10).
- "thunderbolt: apple: Cable info override and TMU DTS pulse"
  (`thunderbolt_apple.cable_info_or`, bit 11).
- "thunderbolt: tunnel: macOS AUX hop credits quirk" (bit 12).

`apple_dp_quirks` bits: 0 NFC, 1 DP OUT CS_3 bit 8, 2 DP IN CS_3 pulse,
3 no LTTPR_NS, 4 DP IN AUX credits/IFC, 5 AUX egress FC, 6 no DP resource
ops, 7 router ops 0x31/0x32, 8 SWITCH 0x36 bit 2 (late; superseded by
cable_info_or), 9 host TMU off, 10 no retimer scan, 11 TMU DTS pulse,
12 macOS AUX credits. 8191 = all.

## Hazards found the hard way

- Raw /dev/mem access to any ATC block while its power domain is off
  raises an asynchronous SError and panics the kernel. The atc1 crossbar is
  off whenever nothing is plugged in. Check runtime PM status first.
- `appledrm` retires unused external DCPs at boot; DPTX calls then fail
  with -112 unless booted with `appledrm.retire_unused=0`.
- `dcp_dptx_connect` in Linux calls `phy_set_mode_ext(PHY_MODE_DP)`, which
  would drop USB4 on that port; the test hook bypasses it.
- The whole USB4 domain is re-initialised on every plug (ACIO power-cycles),
  so per-plug host router state (TMU, 0x36) resets each time.

## What we would like from the reviewer

- Point out assumptions above that are wrong or untested.
- Say which model of DPRX_DONE (item 4) fits the evidence, and what test
  would tell them apart.
- Suggest differences between Linux and macOS that our trace coverage
  could not show, and how to observe them under the clean-room rules.
- Flag anything in the WIP kernel commits that could make a test invalid
  (e.g. a quirk applied at the wrong time or not at all).
