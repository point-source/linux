# run50: DPRX_DONE to stable picture under macOS (For LLMs)

Written with LLM assistance. Source: the same m1n1 HV trace as
`atc1-dp-macos-trace-run50.md` (macOS 26.6.2, j614c, left port = atc1, OWC
dock -> Dell U4021QW, DCPEXT0 at 0x3a2e00000). It kept recording after
DPRX_DONE until the picture was stable, so no new boot was needed. These
are register, mailbox and DCP log traces only. No Apple binary was
disassembled.

Files:
- `run50-timeline-dprx-to-picture.txt`: everything below in order, from
  871.70 to 890. It merges:
  - AP MMIO;
  - CM config writes (dock EEPROM bit-banging left out);
  - DPTX ep 0x2c calls with data words;
  - DCP syslog.
- `run50-epicep2c-decoded.txt`: every ep 0x2c message, with full data.

Times are host seconds (1797639xxx); only the last digits are shown.
DCP, config and syslog events come from synchronous hooks. MMIO events
are batched and can lag a few ms.

**Callback numbering.** DCP->AP callbacks and AP->DCP calls share
numbers but are different things. AP->DCP cmd 12/11/6 are
validateConnection/connectTo/requestDisplay. DCP->AP cmd 12/6 below
are callbacks.

## Answer to request 2: atc1-dpin0 after modeset (the likely Linux gap)

The AP touches dpin0 only at 870.89, at 871.62 (both in the run50
note), and here. It never touches dpin1.

```
884.408 dlog set_mode: timingID 85 colorID 95
884.910 dlog mode_set_gated: 5120x2160@59 Hz DSC=NO VRR=NO link: 1
884.913 dlog IOMFB: power off -> on
885.077 dlog switch to normal mode succeeded
885.143 dlog HPDMonitor: off -> on: isPlug:1 ...
886.684 R dpin0+0x4  0x389e50004 = 0x2
886.684 R dpin0+0x0  0x389e50000 = 0x4      (was 0x5 at 870.898)
886.686 R dpin0+0x4  = 0x2
886.686 W dpin0+0x4  = 0x2                  <- clears bit 1 (write 1 to clear)
886.716 R dpin0+0x4  = 0x2 ; R +0x0 = 0x4 ; R +0x4 = 0x2
886.716 W dpin0+0x4  = 0x2                  <- second clear, 30 ms later
886.725 AP->DCP call group 8 cmd 9, data 00000000 00000000 00000000 00000000
886.730 DCP->AP reply group 8 cmd 9, data 0 x4
```

- The HV does not log interrupts. These two read/clear bursts, with
  nothing in dpin0 before them since 871.62, look like the AP's
  irq 1834 handler. The event comes **1.77 s after power-on** (884.913).
- The AP's response:
  1. read +0x4 (0x2) and +0x0 (0x4);
  2. **write 0x2 to +0x4**;
  3. 30 ms later, the same again;
  4. then **an AP->DCP call on ep 0x2c, group 8 cmd 9** (setHPD is
     group 8 cmd 8), with 16 zero bytes. DCP answers with 16 zero bytes.
- +0x0 changed from 0x5 (at DP IN enable) to 0x4: bit 0 is clear.
- **After this the macOS DCP log has no "HPD removed".** No further
  dpin0 accesses follow, and the picture stays.

Linux: +0x4 latches 0x2 at the first modeset and is never cleared, and
DCP logs "HPD removed" about 1.4 s after power-on.

**Test:**
- handle irq 1834, or poll for it;
- when +0x4 bit 1 is set, write 0x2 to +0x4 (twice if it re-latches);
- then send DCP group 8 cmd 9 with 16 zero bytes on ep 0x2c intf 1.

## Answer to request 1: DPTX callbacks after DPRX_DONE (ep 0x2c intf 1)

Data words are little-endian dwords as decoded. "=" means the reply
data equals the call data.

```
873.144/167 group 8 cmd 8 (setHPD)  AP call: word4 = 1      (reply =)
876.178 cmd 21 (0xa0 bytes)  call: 01000000 0 0 0 ffffff00 ... 00140000 70080000 705ff229 d76a8a27 00000a00 10ac0542 0 141f0104 b55d2778 "DELL U4021QW"   reply =
876.193 cmd 7    call: all 0                 reply word4 = 0x82
876.204 cmd 13   call: all 0 (0x30)          reply all 0
876.220 cmd 7    reply word4 = 0x82
876.240 cmd 15   call/reply all 0
876.254 cmd 5    call/reply all 0 (0x10)
876.269 cmd 12   call word4 = 0              reply =   <- AP does the DP PHY/PLL writes inside this callback (876.275-876.292)
876.302 cmd 9    call word4 = 0x1e           reply =   <- AP routes the crossbar inside this callback (876.310-876.319)
876.333 cmd 6    call/reply all 0 (0x10)
876.346 cmd 12   call word4 = 4              reply =
876.355 group 1 cmd 3 (0x50)  call: 0 0 0 0 00000004 04d808de e0279600 0 ... 0   reply = (whole 80 bytes echoed)
876.390 cmd 2    call all 0                  reply: 0 0 0 0 0 00000003 00000003 0
876.403 group 1 cmd 3  same as 876.355, reply =
884.374 cmd 2    reply: word5 = 3, word6 = 3
884.418 group 1 cmd 4  call: 00000004 0 x17 00000110 0      reply: 00000004 then all 0 (word18 0x110 cleared)
884.440 cmd 7    reply word4 = 0x82
884.448 cmd 13   all 0
884.457 cmd 7    reply word4 = 0x82
884.777 group 1 cmd 4  call: 00000004 0 0 0 64c23d36 34f66cf2 e0279600 0 806cef40 ffffffff 58eaf640 ffffffff 0 0 00000060 0 18840941 ffffffff 00000098 0
                       reply: 00000004 0 0 0 00000000 34f66cf2 e0279600 0 then all 0
884.792 cmd 7    reply word4 = 0x82
884.801 cmd 13   all 0
884.815 cmd 7    reply word4 = 0x82
884.904 group 1 cmd 4  call: 00000004 ffffffff 00000007 0 00190000 00000060 0 ... 709af740 ffffffff 00000ea0 0
                       reply: 00000004 ffffffff 00000007 0 00000000 00000060 0 0 then all 0
886.690/695 group 1 cmd 4 (seq 0x23)  call: 00000004 69706378 0 ... words14-18 = 1, 2, 0x18, 0xbb80, 0xc0
                       reply: 00000004 69706378 then all 0
886.725 group 8 cmd 9  AP -> DCP call, all 0; reply all 0
```

Observations:
- **cmd 7: macOS always replies word4 = 0x82**, six times. Linux reports
  0x1e for what it names GET_MAX_LINK_RATE. Please check which cmd
  number Linux answers with 0x1e, and try 0x82 for cmd 7.
- **group 1 cmd 4: the reply keeps words 0-3 and 5-7, sets word 4 to 0,
  and zeroes words 8-19.** That holds for all four calls:
  - at 884.418, word 18 = 0x110 is cleared;
  - at 884.777, the pointer-like words 8-11 and 16-17 are cleared.

  So the AP returns the first 32 bytes with word 4 (the result word)
  zeroed, and nothing beyond 32 bytes. That matches what Linux does,
  provided Linux also zeroes bytes 32-79.
- group 1 cmd 3 is echoed in full (word 4 = 4 kept).
- For seq 0x23 the reply is logged 5 ms before the call. That is the
  tracer's order, not the wire order. The call's words 14-18 (1, 2,
  0x18, 0xbb80 = 48000, 0xc0) look audio-related; this is a guess.
- AP->DCP traffic on ep 0x2c after DPRX_DONE: setHPD (873.167) and
  group 8 cmd 9 (886.725). Traffic on the other DCP endpoints is
  iomfb/AV framework messages. It is not included here.

## Answer to request 3: AP MMIO from set_mode to the first frame

There is **none** in any traced range (atc-phy1, the whole core, dpxbar,
dpin0/1, acio1 regs 1-4, usb-drd1 3/6, PMGR1/PMGR3) from 876.32 to
886.68. All DP PHY and crossbar programming happens earlier, inside the
cmd 12 and cmd 9 callbacks at 876.27-876.32. The values are the same as
run33. Next comes the dpin0 IRQ handling at 886.68, then only PMGR1
+0x170 power cycling from 893.6 (not ATC1).

## Answer to request 4: CM config writes from DPRX_DONE to the picture

- **No writes to DP IN 0:5 or DP OUT 101:10, and no path/hop changes on
  the video path (hop 9).** The CM only reads 101:10 PORT 0x3b (876.360)
  and 0:5 DP_COMMON_CAP (876.373/378, still 0xaa402334).
- Other CM writes in the window, unrelated to video:
  - dock route 1 SWITCH 0x297 = 52535050, 0x298 = various, 0x239 = 1, a
    few times (871.96-873.30);
  - 0:1 sideband reads (PORT 0x17 = 0x8000010a);
  - router ops 0x33;
  - route 1/101 SWITCH 0x4, 0x29, 0x1a9, 0x2a9, 0x1c0, 0x2c0 (see lead
    F);
  - path entries for adapters 1:7 and 101:8 at 885.62-885.70 (a separate
    tunnel, not DP IN 0:5).

## Answer to request 5: DCP syslog around the first frame

```
876.503 plug_gated: display HPD asserted.
880.897 hotPlug_notify ; 882.208 power off -> on ; 882.360 Forcing link status to true for synched-pipe config
884.103 set_digital_out_mode: Modeset requested colorID 95, timingID 85
884.137 power on -> off ; 884.173 shutdown_link_gated (link status 0, ioav i/f closed)
884.408 set_mode ; 884.415 plug gated: modeset received.
884.910 mode_set_gated: 5120x2160@59 Hz DSC=NO VRR=NO link: 1
884.913 power off -> on
884.956 program_frame_size: pixel_clock 703750000, vid0 351875000
885.063 DPTX Generic SDP base index missing ; 885.065 Enabling Dynamic SDP allocation
885.077 switch to normal mode succeeded
885.143 HPDMonitor: // off -> on: isPlug:1 un/plug.aborted: 00 un/plug.notified:01 unplug.was_called:0
888.537 dither ... (normal operation; no unplug/HPD removed lines)
```

macOS gets a dpin0 event 1.77 s after power-on and answers it as shown
above. Linux gets "HPD removed" at +1.4 s. The two are probably the same
event, handled on macOS and ignored on Linux.
