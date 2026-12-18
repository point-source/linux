# run48: DCPEXT0 DPTX port EPIC traffic for a USB4 DP tunnel (For LLMs)

Written with LLM assistance from m1n1 hypervisor traces of macOS 26.6.2 on the j614c (T6041).
These are mailbox/EPIC payloads and MMIO only. No Apple binary was disassembled.

## Setup and provenance

- Bootloader branch `usb4-trace`, uncommitted m1n1 build with the hv_rendezvous time-based timeout and the watchdog report.
- Guest RAM capped at 32 GB (`M1N1_HV_MAX_MEM_GIB=32`), CPU 15 reserved for the HV watchdog.
- Tracers:
  - `trace_dcp.py` with `TRACE_DCP=dcpext0`, plus the runtime patches `dcp_safe.py` and `dcp_txpatch2.py` in this directory. These made AP->DCP 0x85 ring writes get read, and stopped undecodable messages from pausing the guest.
  - `trace_nhi.py` and `trace_acio.py` on acio1 / atc1-dpxbar / atc-phy1.
- Chain: OWC TB3 dock -> Dell U4021QW on the left port that is **atc1** (USB4 domain 1). DP IN 1:0x0:5 -> DP OUT 1:0x101:0xa.
- The capture is the third replug while signed in (plug at about host time 1797554811). Times are host wall clock.
- The EPIC payloads are in the 26.6 "compact" format that Linux's `drivers/gpu/drm/apple/afk.c` already implements. `decode_compact.py` (this directory) decodes trace_dcp's raw dumps with that layout.
- Decoded listings:
  - `epicep2c-decoded.txt`: endpoint 0x2c, interface 1 = the DPTX port service;
  - `dptxport-decoded.txt`: endpoint 0x2a, interfaces 9 = dcpav-service-epic and 11 = dcpdp-service-epic.
- Raw logs: `run48.console`, `run48.log`, `run48.vuart`.

## Which endpoint carries the DPTX port

On this firmware the DPTX port calls (validateConnection, connectTo, requestDisplay, DCP->AP link callbacks) are on **endpoint 0x2c ("epicep2c"), interface 1**, not on 0x2a. 0x2a carries dcpav/dcpdp service reports. This matches Linux's choice of EPIC2C_ENDPOINT for `DCP_FIRMWARE_V_26_6_T8140`, so T6041 needs the same.

## AP -> DCP calls for the tunnel (endpoint 0x2c, interface 1, group 0)

Payloads are as sent; each reply echoed the same two words.

```
812.371  cmd 12 validateConnection  data[0]=0x00002101 data[1]=0x00008011  (data_len 0x30)
812.393  cmd 11 connectTo           data[0]=0x170a2101 data[1]=0x00008011  (data_len 0x20)
812.406  cmd 6  requestDisplay      (zeros, data_len 0x10). DCP replied at 812.498, after the callbacks below
~813.95  group 8 cmd 8 (setHPD)     data at +0x10 = 1
```

- Target `0x8011`: CORE=1, ATC=1, DIE=0, CONNECTED (DCPDPTX_REMOTE_PORT_* in dptxep.h).
  - DCPEXT0 is used with **core 1, atc 1** for this port.
  - In run25 the atc0 port was also driven by DCPEXT0, so which dcpext macOS uses is dynamic. It is not a fixed atc<->dcpext pairing.
- The first word is **not** 0x100 (validate) or 0 (connect) as Linux sends:
  - validateConnection: 0x00002101;
  - connectTo: 0x170a2101.

  The bytes are 01 21 0a 17. 0x0a equals the DP OUT adapter number (101:**10**). The meaning of the other bytes is not known from this one capture; a second display or port would show which bytes vary.

## DCP -> AP callbacks after requestDisplay (with the AP's replies)

Command numbers follow the DPTX_APCALL_* enum in dptxep.h. Reply value = the word at +0x10 of the reply data.

```
812.415  cmd 26 (not in Linux's enum)         reply 0
812.431  cmd 18 GET_SUPPORTS_HPD               reply 1
812.461  cmd 0  ACTIVATE                       reply 0
812.485  cmd 10 GET_MAX_LANE_COUNT             reply 4
812.498  (requestDisplay reply)
817.111  cmd 21 SET_TILED_DISPLAY_HINTS        data has EDID-like bytes ("DELL U4021QW")
817.123  cmd 7  GET_MAX_LINK_RATE              reply 0x82
817.140  cmd 13 GET_SUPPORTS_DOWN_SPREAD       reply 0
817.165  cmd 7  GET_MAX_LINK_RATE              reply 0x82
817.192  cmd 15 SET_DOWN_SPREAD
817.204  cmd 5  WILL_CHANGE_LINK_CONFIG
817.220  cmd 12 SET_ACTIVE_LANE_COUNT 0
817.418  cmd 9  SET_LINK_RATE 0x1e (HBR3)
817.446  cmd 6  DID_CHANGE_LINK_CONFIG
817.455  cmd 12 SET_ACTIVE_LANE_COUNT 4
817.468  group 1 cmd 3 (SET_DRIVE_SETTINGS?)  data 04000000 c7a12e96 e0c7ad00 ...
817.498  cmd 2  GET_MAX_DRIVE_SETTINGS         reply 3, 3
...      then GET/SET drive settings, more GET_MAX_LINK_RATE (0x82)
```

The AP answers GET_MAX_LINK_RATE with **0x82**, which is not a plain DP rate code. DCP then sets HBR3 (0x1e).

## Timeline against USB4 config space and MMIO (same host clock)

```
812.148-.156  atc-phy1[14]+0=0x280001, [39]+0x14=0x90 x4
812.315       DP IN 0:5 DP_COMMON_CAP = 0x08402334   (no DPRX_DONE)
812.371       validateConnection
812.393       connectTo
812.406       requestDisplay -> DCP callbacks: GET_SUPPORTS_HPD, ACTIVATE, GET_MAX_LANE_COUNT
812.445       dpxbar+0x30 = 0 (x2)
812.610       DP_COMMON_CAP = 0xaa402334   <- DPRX_DONE (bit 31)
~813.95       setHPD(1)
817.111-.5    link config callbacks (rate HBR3, 4 lanes)
817.226-.407  DP PHY/PLL writes on atc-phy1 (same values as run33/run25)
817.424-.431  crossbar routing (same values as run33/run25)
```

## What this changes from run33

- run33 had no DCP capture. It showed DPRX_DONE about 0.58 s after the CM enabled DP IN, with the crossbar unrouted.
- In this run, **validateConnection, connectTo, requestDisplay and DCP's ACTIVATE callback all come before DPRX_DONE** (about 0.2 s before). The crossbar and PHY are still unrouted at that point.
- So it is no longer safe to say DCP plays no part in DPRX_DONE. Two candidates for Linux, either or both:
  1. the CM-side differences listed in dp-tunnel-macos-trace-run33.md;
  2. Linux never sends validateConnection / connectTo / requestDisplay for a tunnel, and when it does, it uses different first words.

  The cheapest test: on DP tunnel activation, call validateConnection(0x2101, target) and connectTo(0x170a2101, target) on epicep2c interface 1, then requestDisplay, and see whether DPRX_DONE sets.

## Caveats

- The USB4 TX packet decode in this run is degraded after the first replug: TX types show as "WRITE?" and write data is missing. The likely cause is that trace_nhi's cached DART page tables went stale after the ACIO power cycle. RX replies (the DP_COMMON_CAP values above) are plausible and consistent with run33. For the CM write sequence, use run33.
- The tracer only saw replies to AP->DCP calls when DCP sent them; the logging order around 813.9 (setHPD) is approximate.
