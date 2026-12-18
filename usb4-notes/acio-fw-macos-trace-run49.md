# run49: ACIO RTKit mailbox and firmware syslog under macOS (For LLMs)

Written with LLM assistance. Source: m1n1 HV trace of macOS 26.6.2 (25G83)
on the j614c (T6041), 2026-12-18. These are register, mailbox and
firmware log traces only. No Apple binary was disassembled. Answers
requests 1 and 2 of `dp-tunnel-linux-findings.md`.

## Setup

- Same chain and port as run33 and the Linux tests: OWC dock (route 1),
  Dell U4021QW (route 0x101), left port = atc1 / acio1. DP IN 0:5 to
  DP OUT 101:10. The chain was plugged in once after sign-in.
- Tracers:
  - new `hv/trace_acio_asc.py` (bootloader `usb4-trace` branch) on
    `acio-cpu1` (mailbox 0x389108000) and `acio-phy-cpu1` (mailbox
    0x38b148000). It logs every mailbox message with raw words and
    decodes the RTKit syslog from ACIO SRAM, using Linux's rule
    phys = iova - 0x10000000 + 0x389080000;
  - `trace_nhi.py` (ring 0) and `trace_acio.py` (MMIO), as in run33.
- Times are host clock seconds; only the last digits are shown (5039.705
  means 1797635039.705). Mailbox and NHI hooks are synchronous, so their
  order is exact.
- Files: `run49-acio1-fw-syslog.txt` (every syslog line),
  `run49-asc-mailbox.txt` (every mailbox message, both coprocessors).
- The guest panicked 21 s after DPRX_DONE with an AMCC
  `UNEXP_RT_HIT_DIR` error, about 0.1 s after the dock's Ethernet
  driver started. That was after everything below, and probably comes
  from the HV memory setup, not the DP path.

## Result 1: lane init parameters are 0x415 under macOS, 0x411 under Linux

The router 0 SWITCH 0x36 write is what starts lane init. Under macOS it
happens at plug, before the link comes up, and bit 2 is set:

```
5038.707 fw  #ACIO FW IS READY#, FW state=1
5039.238 CM  ACK_PLUG_EVENT 0:5, 0:6
5039.321 CM  router op 0x31 (data 0, metadata 0)   -> data0 0x14, metadata 2
5039.652 CM  router op 0x32 (data 0, metadata 0x101)
5039.698 CM  rd r0 SWITCH 0x36 = 00000000
5039.701 CM  wr r0 SWITCH 0x36 = 00000415
5039.705 fw  lane_init.c:194 Entering Phase 1. action=0
5039.709 fw  lane_init.c:92  Lane init parmas = 0x00000415
5039.756 fw  Entering Phase 2 ... 5040.219 both lanes in CL0
```

Linux's firmware log has `Lane init parmas = 0x00000411` on every plug.
Lead B wrote 0x415 at DP tunnel activation. That is after lane init, so
the firmware never used it. **Test:** find what writes 0x411 under Linux
(lane init starts about 4 ms after that write), and write 0x415 there
instead, before lane init. If nothing on the Linux side writes it,
write 0x415 yourself after FW ready, before the link comes up. Ideally
do it right after ops 0x31 and 0x32, as macOS does.

## Result 2: no at_rt timeouts under macOS

The macOS syslog has no `w_speed_transport.c ... at_rt ...
register=8` lines. This confirms they came from Linux's retimer scan
(now skipped on Linux).

## Result 3: TMU CONFIGURED, which Linux's firmware never logs

```
5077.043 wr 0:1 PORT 0x29 = 0004000e       (same value as Linux)
5077.177 router op 0x33
5077.288 wr r1 SWITCH 0x1a9 = 20010160; 5077.314 = 20110160
5077.357 wr 0:1 PORT 0x14 = 4814003e        (LANE_ADP_CS_1)
5077.371 wr 0:2 PORT 0x14 = 4814003e
5077.387 wr 1:3 PORT 0x37 = 0814003c
5077.402 wr 1:4 PORT 0x37 = 0814003c
5077.412 wr 0:2 PORT 0x14 = 4814803e
5077.451 wr 0:2 PORT 0x14 = 4824003e
5077.530 wr r1 SWITCH 0x2a9 = 60010160; 5077.550 = 60110160
5077.574 wr 0:1 PORT 0xf  = 00000002        (TMU_ADP_CS_6 DTS set)
5077.609 wr 1:3 PORT 0x10 = 00000002
5077.619 wr r1 SWITCH 0x8 = 00100000
5077.644 wr 0:1 PORT 0xf  = 00000000        (DTS clear)
5077.649 fw  tmu_cpu_manager.c:321 TMU CONFIGURED: is_master=1, mode=1, time_sync_interval=0
5077.737 wr 1:3 PORT 0x10 = 00000000        (DTS clear, far end)
5078.380 wr 1:1 PORT 0x10 = 00000002; 5078.415 wr 101:1 PORT 0x10 = 00100002
5078.460 wr 1:1 PORT 0x10 = 00000000; 5078.556 wr 101:1 PORT 0x10 = 00100000
5078.615 wr r101 SWITCH 0x1b..0x1e = 4afad248 00000009 0 0
5080.810 fw  RX path: null port=0, queue=1, target port=13, hopid=8
5080.822 fw  TX path: src port=13, null port=0, hopid=8
```

The firmware logs TMU CONFIGURED 5 ms after DTS is cleared on host lane
adapter 0:1. macOS does this before the control path (hop 8, port 13)
is set up. In Linux's log the control path comes 0.4 s after CL0 and
there is no TMU line at all. **Test:** pulse TMU_ADP_CS_6 DTS on each link in this order: 0:1 set,
1:3 set, 0:1 clear, 1:3 clear, then 1:1 and 101:1 the same way, as above. Do it before
the DP tunnel, ideally before the control path is set up.

The 37 s from CL0 (5040.2) to 5077 is the dock DROM bit-banging
(SWITCH 0x2c), slowed down by tracing. Nothing else happens there.

## Result 4: nothing from the AP to ACIO between AE|VE and DPRX_DONE

```
5085.393 fw  TX path: src port=15, null port=0, hopid=9
5085.501 fw  TX path: src port=16, null port=0, hopid=10
5085.582 fw  RX path: null port=0, queue=2, target port=16, hopid=8
5085.746 CM  wr 0:5 ADP_DP_CS_0 = c0090400 (AE|VE)
5085.807 / 5085.833  wr 0:5 CS_3 = 00000400, then 0
5085.874 / 5086.208  rd 0:5 DP_COMMON_CAP = 08402334
5086.455 rd 0:5 DP_COMMON_CAP = aa402334   <- DPRX_DONE, 0.71 s after AE|VE
```

- The firmware logs nothing after the port 16 path lines: no DP or AUX
  messages, before or after DPRX_DONE.
- No mailbox message goes either way between AE|VE and DPRX_DONE.
- The CM config sequence for DP is identical to run33 (values and
  order).

## Mailbox traffic overall (request 1)

acio-cpu1 (ACIO), from plug onwards:
- Management: HELLO (fw: 00100000000c000b), HELLO_ACK (ap:
  00200000000c000c), EPMap 0x7 (eps 0, 1, 2) and 0x1 at base 1 (ep 0x20).
  AP starts ep 1 and ep 2 only; **ep 0x20 is never started**. SetAPPower
  0x20, and the fw acks it.
- ep 1, one exchange at boot: fw 0010400010009680, AP
  0010400389089680. The AP answers with the SRAM physical address for
  fw iova 0x10009680.
- ep 2 (syslog): Init count 8, entrysize 80; GetBuf from fw, size 1,
  dva 0x1000d684 (in SRAM). Then only log messages and acks.
- **No other messages at all.** No app endpoint traffic, so the AP does
  not command ACIO firmware over the mailbox for DP.

acio-phy-cpu1 (Type-C PHY coprocessor) boots at the same plug:
- HELLO 00100000000c000c, EPMap eps 0, 1, 0x20, 0x21, 0x22.
- AP starts ep 1 and ep 0x20.
- ep 1 exchange: fw 0010100010007df0, AP 001010038b0c7df0.
- SetAPPower 0x20.
- No other messages, so there is no syslog endpoint on this one and no
  DP-related commands.

## Smaller differences in the syslog

- CL0: macOS logs `error_recovery=1` on both lanes. Linux logs 0.
- Linux logs `RT Broadcast - REMOTE` lines on some plugs. macOS did not
  log them on this plug; Linux's first dock plug did not either.
