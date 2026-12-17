# run33: macOS USB4 DP tunnel bring-up, host-timestamped (For LLMs)

Written with LLM assistance from m1n1 hypervisor traces of macOS 26.6.2 on the j614c (T6041).
These are register and packet traces only. No Apple binary was disassembled.

## Setup and provenance

- Bootloader repo branch `usb4-trace`, m1n1 build 8f72f17a plus the src/ part of `tools/wip-debug.diff`.
- Tracers:
  - `hv/trace_nhi.py` (commits dd7aa774, f4c61356, plus the read32 fix);
  - `hv/trace_acio.py` with `acio_trace("acio1", "atc1-dpxbar", "atc-phy1", verbose=1, regs={"acio1": [0, 4], "atc-phy1": [2, 5, 7, 8, 14, 39]})`.
- Chain: OWC TB3 dock (route 0x1) -> Dell U4021QW (route 0x101) on a **left port that is atc1 / acio1** (USB4 domain 1). The CM pairs host DP IN **1:0x0:5** with DP OUT **1:0x101:0xa**. DCPEXT0 drove it, so DCPEXT0 is not tied to atc0.
- The capture is a replug while signed in: unplug at about 615.6, plug at about 641, DP tunnel at 691.3.
- Files in this directory:
  - `nhi-acio1.txt`: decoded ring 0 control packets;
  - `mmio-acio1-atc1.txt`: MMIO writes;
  - raw `run33.console`, `run33.log` and `run33.vuart`.
- Timestamps are host wall clock (1797549xxx.xxx s; only the last digits are shown below).
- NHI packet times are exact: the hook is synchronous.
- MMIO times are when the event arrived on the host; asynchronous, at most a few ms late.
- **The vuart lines lag by about 14 s** (macOS logged "activating Video path" at 705.6, but the path writes are at 691.4). Do not use the vuart for ordering.
- Offsets are in dwords. The DP IN adapter's DP capability is at PORT 0x9 and DP OUT's at 0x39. So for DP IN:
  - ADP_DP_CS_0 = 0x9
  - CS_1 = 0xa
  - CS_2 = 0xb
  - CS_3 = 0xc
  - DP_LOCAL_CAP = 0xd
  - DP_REMOTE_CAP = 0xe
  - DP_STATUS_CTRL = 0xf
  - DP_COMMON_CAP = 0x10
  - ADP_DP_CS_8 = 0x11

## Main result

**DPRX_DONE sets without DCP or crossbar involvement.**

- macOS enables DP IN (AE|VE) at 691.825.
- DP_COMMON_CAP reads 0x08402334 at 691.936 and 692.076.
- It reads **0xaa402334 (bit 31 set) at 692.407** (nhi-acio1.txt line 28253). That is about 0.58 s after enable; macOS's own log says "463ms".
- At that moment the crossbar is still the all-zero state macOS wrote at unplug (615.88).
- The AP's only crossbar writes before DPRX_DONE are `dpxbar+0x30 = 0` (twice, at 692.150).
- The crossbar routing and the DP PHY/PLL setup come **4.3 s later**, at 696.73 to 696.79.
- No ACIO MMIO other than the ring doorbells and IRQ acks occurs between 691 and 697.
- DCP firmware's own MMIO is not trapped by the HV. However, with the crossbar unrouted, a DCP AUX transaction through DP IN before DPRX_DONE is unlikely.
- Conclusion: the DP IN adapter finishes DPRX discovery on its own once the CM has set the tunnel up. The Linux failure is most likely in the CM-side config sequence below, not in a missing DCP connect.

## Config-space sequence for the DP tunnel (all TX writes, in order)

Path setup through the dock (hop IDs 8 = AUX, 9 = video):

```
691.373 r0x1   p3  PORT  0x4 = 0780000e          (ADP_CS_4)
691.388 r0x101 p1  PORT  0x4 = 0780000e
691.393 r0x101 p1  COUNTERS 0x0 = 0 0 0
691.398 r0x1   p3  COUNTERS 0x3 = 0 0 0
691.411 r0x101 p1  PATH 0x10 = 80005009 00800101
691.423 r0x0   p1  PORT  0x4 = 4b300000
691.431 r0x1   p3  PATH 0x12 = 80000808 00801101
691.494 r0x1   p3  PORT  0x4 = 0780000e
691.513 r0x101 p1  PORT  0x4 = 0780000e
691.519 r0x101 p1  COUNTERS 0x3 = 0 0 0
691.524 r0x1   p3  COUNTERS 0x6 = 0 0 0
691.536 r0x101 p1  PATH 0x12 = 80025008 03801201
691.547 r0x1   p3  PATH 0x14 = 80040809 03802201
691.639 r0x1   p1  PORT  0x4 = 07800000
691.654 r0x0   p1  PORT  0x4 = 4b300000
691.660 r0x0   p1  COUNTERS 0x3 = 0 0 0
691.665 r0x1   p1  COUNTERS 0x0 = 0 0 0
691.684 r0x0   p1  PATH 0x12 = 80082808 03801201
691.689 r0x1   p1  PATH 0x10 = 80041809 03800201
```

DP IN 0:5 and DP OUT 101:10, interleaved:

```
691.326 DP IN  rd DP_LOCAL_CAP (0xd)        = 15c72335
691.321 DP OUT rd DP_LOCAL_CAP (0x3d)       = 00c0a334
691.360 DP IN  ADP_CS_4 (0x4)  0b300000 -> wr 0b300005   (NFC buffers 0 -> 5; macOS set 0 at unplug)
691.403 DP IN  COUNTERS 0x0 = 0 0 0
691.437 DP IN  PATH 0x12 (hop 9) = 80000809 00800101
691.528 DP IN  COUNTERS 0x3 = 0 0 0
691.560 DP IN  PATH 0x10 (hop 8) = 8004080a 03801201
691.623 DP OUT ADP_CS_4 (0x4) wr 00800000 (unchanged)
691.670 DP OUT COUNTERS 0x0 = 0 0 0
691.705 DP OUT PATH 0x10 (hop 8) = 800e0808 03800201
691.717 DP OUT DP_STATUS_CTRL (0x3f) wr 06000000 (CMHS|UF); read back at 691.731 = 04000000
691.742 DP OUT DP_REMOTE_CAP (0x3e) wr 15c72335   (DP IN's local caps)
691.747 DP IN  DP_REMOTE_CAP (0xe)  wr 00c0a334   (DP OUT's local caps)
691.754 DP OUT ADP_DP_CS_0 (0x39) wr 0009044f     (video hop 9)
691.772 DP OUT ADP_DP_CS_1 (0x3a) wr 00004008     (AUX hops 8/8)
691.784 DP IN  ADP_DP_CS_0 (0x9)  wr 00090400
691.803 DP IN  ADP_DP_CS_1 (0xa)  wr 00004008
691.825 DP IN  ADP_DP_CS_0 (0x9)  wr c0090400     (VE|AE)
691.841 DP OUT ADP_DP_CS_3 (0x3c) 00400005 -> wr 00400105   (sets bit 8)
691.859 DP OUT ADP_DP_CS_0 (0x39) wr c009044f     (VE|AE)
691.885 DP IN  ADP_DP_CS_3 (0xc)  wr 00000400     (bit 10), then
691.911 DP IN  ADP_DP_CS_3 (0xc)  wr 00000000
691.921 DP IN  rd ADP_DP_CS_2 (0xb) = 00000040    (HPD; CMMS never set; CS_2 never written)
691.936 DP IN  rd DP_COMMON_CAP (0x10) = 08402334
692.076                                 = 08402334
692.407                                 = aa402334   <- DPRX_DONE (bit 31; bits 29 and 25 also set)
```

Things to compare with Linux tunnel.c / debugfs:

1. **DP IN ADP_DP_CS_3 bit 10 pulse** (0x400, then 0) right after AE|VE. Linux defines only HPDC (bit 9). At unplug (615.93) macOS pulsed bit 9 (0x200, then 0) instead.
2. **DP OUT ADP_DP_CS_3 bit 8** set (0x00400005 -> 0x00400105) before DP OUT AE|VE.
3. **DP IN ADP_CS_4 NFC buffers = 5** at activation (and 0 at deactivation).
4. DP_REMOTE_CAP on DP IN: macOS wrote 0x00c0a334, the value it read from DP OUT LOCAL_CAP. The Linux debugfs showed 0x0840a334. Check whether Linux copies a different value or whether the Dell reports differently.
5. DP OUT DP_STATUS_CTRL CMHS|UF handshake, as in Linux's tb_dp_cm_handshake. It completed (CMHS cleared).
6. The order: macOS enables DP IN before DP OUT, and the CS_3 pulses come after both.
7. CMMS (ADP_DP_CS_2 bit 20) is never set. Bandwidth allocation mode is not used here.

There are also unrelated, recurring bursts of SWITCH 0x2c writes on route 0x1 (about 300 per second, a bit-toggling pattern). They look like EEPROM/NVM bit-banging (compare Linux eeprom.c). They also happen during enumeration and long after DP is up, so they are not DP-specific.

## After DPRX_DONE (AP MMIO)

At 691.934 to 691.939, right after AE|VE (before DPRX_DONE), these were written. macOS writes them at unplug too:
- `atc-phy1[14]+0 = 0x280001`
- `atc-phy1[39]+0x14 = 0x90` (four times)

Then:
- 692.150: `dpxbar+0x30 = 0` (twice).
- 696.728 to 696.763: DP PHY/PLL. The values and order are the same as the run25 atc0 list:
  - `[14]+0=0x280001`
  - `[2]+0xc` 0x11833fd4 -> ... -> 0x11833fef
  - `[5]+0=0x17f803`
  - `[8]+0x34=0x8010c000`
  - `[7]+0x80/84/88 = 0x1e0e021c/0/0x644a00`
  - `[8]+0x08=0x10001`, `+0x18=0x1e1`, `+0=0x81d5c`
  - `[7]+0` 0x10000001 -> 0x10010002
  - `[14]+0` 0x28000d x4 -> 0x29000d
  - `[39]+0x14=0x90` x3
- 696.774 to 696.788: crossbar:
  - `+04=0x1fe +14=0x1fe +24=0x110`
  - `+08=1 +18=1 +28=1`
  - `+34=0 +00=1 +0c=1 +1c=1 +38=1 +2c=1`

  This is identical to run25's atc0 sequence, so with one display on DPIN0 the crossbar values do not depend on the port.
- Unplug crossbar teardown (615.883):
  - `+2c=0 +00=0 +0c=0 +1c=0 +08=0 +18=0 +28=0`
  - `+04=0x1ff +14=0x1ff +24=0x111`

  Then `[39]+0x14=0x90` x4, `[14]+0` 0x28000d -> 0x280001, `[7]+0` 0x10000001 -> 0x1000001a, `[8]+0=0x81d54`.

## Not captured yet

- DCPEXT0 dcpdptx-port EPIC traffic (connectTo arguments). The boot failure that appeared to implicate trace_dcp turned out to be a bad m1n1 build, so a retry with the working build is possible. Since DPRX_DONE does not wait for DCP, this matters for the modeset after DPRX_DONE, not for the Linux DPRX timeout.
- DPIN1 / a second display (the crossbar +0x38 / +0x14 question).
