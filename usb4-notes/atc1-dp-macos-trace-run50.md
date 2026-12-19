# run50: every ATC1 range, DCPEXT0 and PMGR, plug to DPRX_DONE (For LLMs)

Written with LLM assistance. Source: m1n1 HV trace of macOS 26.6.2 (25G83)
on the j614c (T6041), 2026-12-18. These are register, mailbox and
firmware log traces only. No Apple binary was disassembled. Answers the
three requests of the "evening" update in `dp-tunnel-linux-findings.md`.

## Setup

- Same chain and port: OWC dock (route 1) -> Dell U4021QW (route 0x101),
  left port = atc1 / acio1. One plug after sign-in; the display came up.
- Tracers. Every MMIO log line has the ADT name, index, offset and
  absolute address:
  - `trace_dcp.py` on dcpext0, from boot;
  - `trace_acio.py`, reads and writes:

    | ADT node[reg] | phys base | size | notes |
    |---|---|---|---|
    | acio1[0] | 0x389f00000 | 0x100000 | NHI; writes only |
    | acio1[1..3] | 0x389ac0000, 0x389ac4000, 0x389ac8000 | 0x4000 each | Linux "rc" |
    | acio1[4] | 0x389e44000 | 0x4000 | |
    | atc1-dpxbar[0] | 0x38b24c000 | 0x4000 | whole dpxbar |
    | atc1-dpin0[0] | 0x389e50000 | 0x4000 | `atc-dpin`, transport-tunneled = 1, irq 1834 |
    | atc1-dpin1[0] | 0x389e58000 | 0x4000 | `atc-dpin`, transport-tunneled = 1, irq 1835 |
    | atc-phy1[2], widened | 0x38b000000 | 0x40000 | whole core, incl. ADT regs 3-35 and +0x14000-0x17fff, which no ADT range lists |
    | atc-phy1[0], [1] | 0x38aa90000, 0x38a800000 | 0x4000 each | |
    | atc-phy1[36], [37] | 0x38b040000, 0x38b0c0000 | 0x20000, 0x10000 | |
    | atc-phy1[38] | 0x38b140000 | 0x1c000 | except 0x38b148000-0x38b14bfff (PHY coprocessor mailbox, traced by the ASC tracer) |
    | atc-phy1[39..43] | 0x38b200000, 0x38b244000, 0x388000000, 0x388020000, 0x38b250000 | | |
    | usb-drd1[3], [6] | 0x38aa84000, 0x38a080000 | 0x4000 each | ranges Linux's atcphy1 maps |
    | pmgr[0] | 0x502800000 | first 0x4000 | PMGR1 power states |
    | pmgr[0] | 0x502822000 | 0x100 | CIO reset (Linux cio_reset +0x24) |
    | pmgr[1] | 0x508300000 | first 0x4000 | PMGR3 power states |
  - `trace_nhi.py` and `trace_acio_asc.py` (ACIO and PHY coprocessor
    mailboxes, ACIO syslog);
  - mailbox-only watchers on dcpext1/2/3.
- Files (`run50-*`):
  - `timeline-plug-to-dprx.txt`: every AP MMIO access in these ranges
    except NHI, from plug to DPRX_DONE + 0.4 s, merged with the DCP
    calls, firmware syslog and key config writes;
  - `epicep2c-decoded.txt`;
  - `acio1-fw-syslog.txt`.
- MMIO times are host arrival times. They are batched, so they can lag
  a few ms, but their order is the order of access. DCP, config and
  syslog events come from synchronous hooks.
- Not covered: clock-gate registers outside the first PMGR1/PMGR3 pages
  (none were found to trace), and DCP or coprocessor firmware's own MMIO.
  The HV only sees the AP.

## Request 2: DCP instance

macOS used **dcpext0** again (`/arm-io/dcpext0`, ASC 0x3a2e00000,
second reg 0x3a2850000):
- `role = DCPEXT0`;
- `dp-switch-ufp-endpoint = 0`, `dp-switch-ufp-port = 0`,
  `dp-switch-parent` = `display-crossbar0`;
- clock-gates/power-gates 431, nub `external-index = 1`;
- no dptx-phy index property.

The atc1 side: `atc1-dpphy` has `dp-switch-dfp-endpoint = 1` and
`port-number = 2`; `atc1-dpin0` has `dp-switch-dfp-port = 1` and
`transport-index = 0`. The watchers saw no mailbox traffic on dcpext1-3
after the plug. The AP also powered up the **dispext0** domains just
before connectTo (below).

## Request 1: AP MMIO from DP IN AE|VE to DPRX_DONE (complete)

```
869.778 fw   RX path ... target port=13, hopid=8 ; 869.804 TX path src port=13
869.892 W pmgr1+0x3c8 (ps_atc1_pcie)   0x5028003c8: rd 0x300, wr 0xf, rd 0x3ff, wr 0x1000000f
870.393..870.603 fw  video/AUX path lines (ports 15, 16)
870.737 cfg  DP IN 0:5 ADP_DP_CS_0 = 00090400
870.768 cfg  DP IN 0:5 ADP_DP_CS_0 = c0090400 (AE|VE)
870.887 R atc-phy1[2]+0x7000  0x38b007000 = 0x2f0001 ; W = 0x280001
870.887 R/W atc-phy1[39]+0x14  0x38b200014 = 0x90 (x4 each)
870.889 R atc1-dpin0+0x8   0x389e50008 = 0x0
870.891 W atc1-dpin0+0x8   0x389e50008 = 0x3          <-- new
870.898 R atc1-dpin0+0x0   0x389e50000 = 0x5
870.898 R atc1-dpin0+0x4   0x389e50004 = 0x1 (x2)
870.898 W atc1-dpin0+0x0   0x389e50000 = 0x5          (same value written back)
870.898 W atc1-dpin0+0x4   0x389e50004 = 0x1          (same value written back)
870.912 pmgr1+0x340 (ps_dispext0_sys) 0x502800340: rd 0x300, wr 0xf, rd 0x3ff, wr 0x1000000f
870.927 pmgr1+0x348 (ps_dispext0_fe)  0x502800348: rd 0x300, wr 0xf, rd 0x3ff, wr 0x1000000f
870.927 pmgr1+0x350 (ps_dispext0_cpu) 0x502800350: rd 0xf000300, wr 0xf00000f, rd 0xf0003ff, wr 0x1f00000f
871.245 dcp  validateConnection ; 871.268 connectTo ; 871.578 requestDisplay
871.585 dcp  DCP->AP cmd26 ; 871.606 reply
871.611 dcp  DCP->AP GET_SUPPORTS_HPD
871.616 R/W atc1-dpxbar+0x30  0x38b24c030: rd 0, wr 0 (x2)
871.619 R atc1-dpin0+0xc   0x389e5000c = 0x1          <-- new
871.619 R atc1-dpin0+0x10  0x389e50010 = 0x0
871.619 W atc1-dpin0+0xc   0x389e5000c = 0x0          <-- new
871.623 dcp  AP->DCP GET_SUPPORTS_HPD reply (1)
871.631 dcp  DCP->AP ACTIVATE ; 871.645 AP reply
871.658 dcp  GET_MAX_LANE_COUNT ; 871.671 reply (4)
871.678 dcp  requestDisplay reply
871.774 cfg  DP IN 0:5 DP_COMMON_CAP = aa402334  <- DPRX_DONE
```

- There are **no AP MMIO accesses at all** between the ACTIVATE callback
  (871.631) and DPRX_DONE (871.774). None between connectTo and the
  GET_SUPPORTS_HPD callback either.
- Around ACTIVATE, the only AP writes are dpxbar+0x30 = 0 and the
  **atc1-dpin0 +0xc** read-1 / write-0. Both happen while
  GET_SUPPORTS_HPD is being answered, just before ACTIVATE.
- The AP **never** accesses atc-phy1 core +0x14000-0x17fff
  (AUX_TOP_CTRL / AUX_SHM) during this run.
- `atc1-dpin0` is accessed **only** at these two points in the whole run:
  never before the plug and never during link bring-up.
- `atc1-dpin1` is never accessed.
- DPRX_DONE came 0.13 s after the ACTIVATE reply and 1.0 s after AE|VE.
  So in this run it follows the DCP sequence, unlike the run33 reading.
  run33 had no DCP trace, so its timing relative to DCP is unknown.

**Tests for Linux:**
1. Map `atc1-dpin0` (0x389e50000). After DP IN AE|VE, write +0x8 = 0x3.
   Check that +0x0 reads 0x5 and +0x4 reads 0x1.
2. Before or at ACTIVATE, read +0xc and, if it is 1, write 0 there.
3. Power on the dispext domains of whichever DCP drives the port
   (macOS: dispext0, PMGR1 +0x340/+0x348/+0x350, in the order above)
   before connectTo.

## Earlier in the plug (for completeness)

From plug to TMU CONFIGURED, the AP writes:
- acio1 regs 1-4: 31 writes before CL0;
- atc-phy1: 367 writes, mainly regs 0, 1, core and 40-42;
- usb-drd1 regs 3/6: 154 writes;
- PMGR3 +0x120 (`ps_atc1_usb`): 58 writes.

All of it is in the timeline file, in arrival order. Between TMU
CONFIGURED and the control path there are no MMIO writes.

## Request 3: DCP traffic

- ACTIVATE: DCP -> AP at 871.631 (cmd 0, ep 0x2c intf 1, cat 1, status
  0x200, data_len 0x10, all zero). The AP's full reply at 871.645: cat
  2, status 0x200, data_len 0x10, **data 00000000 00000000 00000000
  00000000**. Same as run48. The AP's only actions near it are the
  MMIO accesses above, which come before the callback, not during it.
- From connectTo to DPRX_DONE, the AP sent DCP 7 messages, all on ep
  0x2c (epicep2c). It sent **nothing on 0x2a (dptxport) or 0x24
  (dpavctrl)** in that window; run48 was the same.

## Firmware syslog

Same lines as run49: lane init 0x415, TMU CONFIGURED, then the path
lines. CL0 has `error_recovery=0` this time (run49 had 1), so that
difference with Linux does not matter.
