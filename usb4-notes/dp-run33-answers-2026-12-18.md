# Answers from run33 to the 2026-12-18 macOS trace requests (For LLMs)

Written with LLM assistance. Source: the existing m1n1 HV trace run33 of
macOS 26.6.2 on the j614c (T6041), `hv/trace_nhi.py` ring 0 decode, which
logs every CM request and every read reply with data. No new macOS boot was
needed. No Apple binary was disassembled; these are config-space packets
only. Same chain as the Linux dump: OWC dock (route 1), Dell (route 0x101),
DP IN 0:5 -> DP OUT 101:10, USB4 domain on acio1/atc1. Times are seconds
(run33 host clock, last digits). Plug at ~641.7, DP IN AE|VE at 691.825,
DPRX_DONE first read at 692.407.

`dp-run33-vs-linux-dump.txt` lists every register in
`linux-logs/dp-dump-2026-12-18-142614.txt` whose last macOS value (read or
written, up to 692.5) differs from the Linux dump. Registers macOS never
touched are left out. Hop counter indices, time counters and the known NFC
difference make up most of it; the ones that matter are below.

## New leads, ordered by how cheap they are to test on Linux

### A. macOS never uses QUERY/ALLOC_DP_RESOURCE (request 4)

Linux router 0 ends with ROUTER_CS_25/26 = 0x00000005 / 0x00000011
(ALLOC_DP_RESOURCE for DP IN 5, done). In run33 macOS issues no 0x10,
0x11 or 0x12 on any router, before or after the DP tunnel. Its only router
ops on route 0 are:

```
641.970 wr ROUTER_CS_9..25 = 0 (17 dwords); 641.975 wr CS_26 = 80000031
        done: CS_9 = 00000014, CS_25 (metadata) = 00000002
641.998 wr ROUTER_CS_9..24 = 0, CS_25 = 00000101; 642.003 wr CS_26 = 80000032
        done: data all 0, metadata 00000101
then    0x33 (BUFFER_ALLOC), data 0, at 613, 616, 629, 642.586, 677.7, 687.0,
        698.3, 706.0 (after each topology change)
```

Opcodes 0x31 and 0x32 are not defined in Linux `tb_regs.h`.
**Test:** skip `tb_switch_query_dp_resource` / `tb_switch_alloc_dp_resource`
(and dealloc) for the Apple host router and treat the DP IN as available.
If that alone is not enough, add the 0x31 then 0x32 (metadata 0x101)
pair at plug, in that order, before the DP tunnel.

### B. Router 0 vendor capability at 0x35, dword +1 (0x36)

Header at 0x35 = 0xca0005ff in both. macOS at plug:

```
642.044 rd r0 SWITCH 0x36 = 00000000
642.047 wr r0 SWITCH 0x36 = 00000415
```

Linux dump has 0x00000411 there (bit 2 clear). Linux does not write this
register, so something else sets 0x411 under Linux. **Test:** write 0x415
(or set bit 2) after plug, before the DP tunnel. This is right after the
0x31/0x32 ops, so it may belong with lead A.

### C. at_rt register=8 timeouts are Linux's retimer scan (request 2)

Linux dump, 0:1 USB4 port cap: PORT_CS_1 (0x17) = 0x07220008, PORT_CS_2
(0x18) = 0x50555355. Decoded: sideband write (WNR), target retimer, index
2, address 8 (USB4_SB_OPCODE), data "USUP" (UNSET_INBOUND_SBTX), RC set
(no response). The firmware logs this as `w_speed_transport.c:398 ...
at_rt ... register=8`, which also explains why it comes right after CL0,
when Linux scans retimers.

macOS never targets a retimer: in all of run33, its only PORT_CS_1 writes
on 0:1 are 0x8000010a / 0x0000010a, a read of sideband register 0x0a
from the router (target 0), 18 times. It never writes PORT_CS_2. So macOS
should not get these timeouts. The syslog itself was not captured, so
this is inferred from the config traffic.
**Test (low priority):** skip retimer enumeration on the Apple host ports.
It is probably harmless, since PCIe works.

### D. TMU (request 3)

- Router 0 TMU (cap at 0x1b, header 0x43200335): macOS never writes
  TMU_RTR_CS_0..3. TMU_RTR_CS_3 (0x1e) reads 0x00000000 at 678.293 and
  679.119, so TS packet interval is 0. Linux has 0x03e80000 (1000,
  uni-directional LowRes).
- Adapter TMU_ADP_CS_6 (DTS, bit 1) pulse on both ends of each link, at
  678.1 to 679.1:
  ```
  678.117 r0 p1 0xf = 2    678.154 r1 p3 0x10 = 2
  678.190 r0 p1 0xf = 0    678.229 r1 p3 0x10 = 0
  678.912 r1 p1 0x10 = 2   678.948 r101 p1 0x10 = 00100002
  678.994 r1 p1 0x10 = 0   679.079 r101 p1 0x10 = 00100000
  ```
- Router 101 (TBT3 Dell) local time written right after:
  `679.147 r101 0x1b = d23e4768, 0x1c = 8, 0x1d = 0, 0x1e = 0`.
- No other TMU writes on routers 0, 1 or 101.

**Test:** leave TMU off on the host router (interval 0), to match macOS.

### E. DP IN 0:5 reads (request 5)

macOS never reads or writes 0:5 PORT offsets above 0x13, so there is no
vendor-specific capability access. The complete list of 0:5 accesses
from 691.0 to 692.6 (requests, plus read data):

```
691.326 rd 0xd  = 15c72335          (DP_LOCAL_CAP)
691.353 rd 0x4  = 0b300000; 691.360 wr 0x4 = 0b300005; rd = 0b300005; wr 0x4 = 0b300005 again at 691.456
691.403 wr COUNTERS 0x0 = 0 0 0
691.437 wr PATH 0x12 = 80000809 00800101
691.528 wr COUNTERS 0x3 = 0 0 0
691.560 wr PATH 0x10 = 8004080a 03801201
691.747 wr 0xe  = 00c0a334          (no read first)
691.782 rd 0x9  = 00090400 -> wr 00090400
691.796 rd 0xa  = 00004008 -> wr 00004008
691.822 rd 0x9  = 00090400 -> wr c0090400
691.878 rd 0xc  = 00000000; 691.885 wr 0xc = 00000400
691.908 rd 0xc  = 00000400; 691.911 wr 0xc = 00000000
691.919 rd 0xb  = 00000040
691.936 rd 0x10 = 08402334
692.076 rd 0x10 = 08402334
692.407 rd 0x10 = aa402334          <- DPRX_DONE
```

No CS_2 writes and no DP_STATUS_CTRL access on DP IN.

### F. Other differences in the dump diff (probably not DP)

- Dock and Dell link controller (vendor cap 6) SX_CTRL-like dwords. macOS
  writes r1 0x1a9 = 20110160, r1 0x2a9 = 60110160, r101 0x1a9 = 60110160,
  r101 0x2a9 = 20000160. Linux has 00010160 / 40010160 / 40010160 / 00000160 (corrected; r1 0x1a9 was misquoted as 40010160).
  By Linux's TB_LC_SX_CTRL bit names, macOS also sets bit 20 (L2C) and
  bit 29 (SLI) on these.
- r101 0x2c0 (vendor cap 6): macOS writes 00000002; Linux has 80000002.
- r101 0x29 (vendor cap 1, plug events): macOS writes 00005e01; Linux has
  00005e05 (bit 2, USB_DISABLE, clear under macOS).
- DP OUT 101:10 ADP_DP_CS_3 (0x3c): macOS writes 00400105 (bit 22 kept
  from the 00400005 it read). The Linux dump has 00000105.

## Still needs a macOS boot

- Requests 1 and 2 as asked: the ACIO RTKit mailbox and syslog under
  macOS. Run33 did not trace the ACIO ASC. This is worth a boot only if
  A to D do not fix DPRX.
- Request 6: a full dump. The diff above covers every register macOS
  touched; registers it never touched are not in the trace.
