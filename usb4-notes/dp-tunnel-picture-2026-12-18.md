# T6041 USB4 DP tunnel: first picture, the 1.5 s teardown, and the 0x2b AV interface (For LLMs)

Date: 2026-12-18, evening session. Machine: j614c (T6041), Gravity Linux 44,
kernel 7.3.0-tbpcie+ (local tree, not the public branch). Topology: left
port (atc1/acio1, NHI 389f00000) -> OWC TB3 dock (route 1) -> Dell U4021QW
(route 0x101, own TB controller). DP IN 0:5 <-> DP OUT 101:10, video hop 9,
AUX hop 8. DCP is dcpext0 (`3a2e00000.dcp`).

Sources: Linux live probing and logs (`linux-logs/dp-test-2026-12-18_17-18.log`),
and excerpts from the macOS run50 HV trace (register, mailbox and EPIC
traffic only). No Apple binaries were examined.

## Status

- **Pixels reach the Dell.** Twice this session a DCP self-retry
  survived and the Dell showed the real desktop (17:56:46 and 18:10:24,
  5120x2160).
- Needed for that, on top of the earlier work: the run50 atc-phy1 DP PLL
  replay (`dp-test.sh` `PLL=1`) and the crossbar route dpin0 <- dispext0
  (`XBAR=1`, `debug_route` sysfs). Full command:
  `QUIRKS=24576 DPIN=1 HPD=1 MON=20 PLL=1 XBAR=1 LINKRATE=0x82 dp-test.sh dcp 3a2e00000.dcp`.
- **Blocker 1, the teardown:** after almost every DCP power-on the DCP logs
  `IOAVVideoInterface terminated` -> `unplug_gated: display HPD removed`,
  then retries every ~6.5 s. 2 of ~119 power-ons survived.
- **Blocker 2, flicker:** when a power-on survives, the picture flickers
  (often at 60 Hz, sometimes at 30 Hz). At 60 Hz it ended in permanent
  "scanning for signal" after ~5 min. At 30 Hz it dropped once and
  recovered by itself.

## Blocker 1: the teardown is a fixed ~1.5 s timer

- The DCP's own "Time Elapsed between Hotplugs" from plug to `HPD
  removed`: 1500, 1469, 1470, 1487, 1486, 1544 ms. That is a timeout, not
  a race. The survivors probably got whatever it waits for in time.
- The DCP syslog of a surviving power-on and a failed one are identical
  up to the teardown. The `updateFrequencies EDT ERROR: getClockFrequency(0)
  (24000000) < videoClock 173500016` line appears in both, so it is not
  the discriminator.
- Ruled out as the trigger (the teardown still happened):
  - no dpin0 IRQ forwarding; W1C of dpin0 +4 only; AP->DCP 8:9 (HPD IRQ);
  - cmd 7 link-rate reply 0x82 (macOS value) instead of 0x1e;
  - `appledrm.enable_dpavctrl=1 appledrm.hdmi_audio=0`: the DPAV
    controllers on 0x24 open, and the 0x29 `dcpav-device-epic` /
    `dcpdp-device-epic` services now match (before, `hdmi_audio=1` made
    `avep_init` own 0x29 and drop them as "unable to match"). No change.
  - HDCP on 0x2d (commit "serve and activate T6041 HDCP controllers on
    0x2d", `appledrm.enable_hdcp=1`): both controllers activate (ret 0),
    the DCP opens an `hdcp-auth-sess` pair 70 ms after each power-on, but
    never calls cmd 7 on it. Teardown unchanged.

### Lead: endpoint 0x2b is the AV interface on T6041, and Linux never opens it

- On T6041, 0x2b carries `dispext0:dcpav-video-interface-` and
  `dcpav-audio-interface-`, not HDCP. (The m1n1 tracer labels 0x2b
  `[hdcp]`, which is misleading here.)
- Each cycle: at plug the DCP publishes a new video/audio pair on 0x2b
  (interfaces 1/3, then 5/7, 9/11, ...). About 1.5 s later it logs
  `IOAVVideoInterface terminated` and sends type 14 (teardown) for that
  pair.
- Linux serves 0x2b with the generic compact aux ops (zero replies) and
  never calls it.
- macOS run50 (decoded with `decode_compact.py`, 0x2b):

| t (s) | dir | intf | call |
|---|---|---|---|
| 876.797 | AP | 1 | type 0x12 (start) |
| 876.916 | AP | 3 | type 0x12 |
| 876.920 | AP call | 1 (video) | group 1 cmd 33, data_len 0x8030, header u64 max_size = 0x8000 |
| 877.063 | DCP | 1, 3 | type 0x11 announce (logged after the AP TX; ordering in the tracer is loose) |
| 877.299 .. 884.866 | AP calls | 3 (audio) | group 1 cmd 19 (0x8030), cmd 15, group 1 cmd 18 (0x8030), cmd 14, group 1 cmd 16 (0x40030), cmd 20, cmd 13, cmd 4, cmd 6 |
| 882.849 | AP call | 1 (video) | cmd 22 (data_len 0x30) |
| 882.853 | AP call | 1 (video) | group 1 cmd 33 (0x8030) |
| 884.913 | | | DCP power-on; no 0x2b traffic in the next 1.5 s |

- The 48-byte header (`max_size`, pad, `used_size`, pad) is the same one
  `av.c` `dcp_audiosrv_osobject_call` uses, so cmd 33 looks like an
  OSObject fetch from the video interface.
- Test commit "test switch to open the T6041 0x2b AV video interface":
  `appledrm.av_video_open=1` (0644) sends group 1 cmd 33 with that header
  as soon as a video interface appears, and logs ret / used_size / first
  32 bytes. **Built, not yet booted.**
- If the call is answered but the teardown remains, next: add cmd 22 on
  the video interface, and the audio interface sequence above.

### Other macOS notes from run50 (power-on window)

- 0x2d (remote alloc): DCP link-state reports in the tail word
  (`xx5011e0`; state byte 0x25, 0x20, 0x00, 0x01, 0x04). Linux sees the
  same sequence on 0x24/0x29/0x2b/0x2d.
- At boot macOS activates the 0x2d HDCP controllers with group 4 cmd 6
  (interface 1 at boot, interface 3 later) = `dcp_activate_hdcp`.
- After the picture, macOS does no PHY, crossbar or dpin0 MMIO except two
  dpin0 +4 clears (886.684, 886.716).

## Blocker 2: flicker and loss of lock

- During flicker and drops nothing host-visible changes: DP IN CS_2/CS_3,
  DP OUT CS_2/CS_3, dpin0 +4/+c, PHY +7034 all stay put
  (`dp-test.sh watch`). DCP/DRM log nothing. Video keeps flowing at
  ~10.4 M packets/s (hop counter 0x0006 on 1:3 and 101:1).
- So the loss of lock is inside the Dell, after its DP OUT. Worse at
  60 Hz than 30 Hz: fits a link-margin or stream-clock mismatch.
- DP OUT 101:10 `ADP_DP_CS_3` (port dword 0x3c): bits 31:24 and bit 22 are
  write-1-to-clear event bits, bit 8 is a plain control bit. Read
  `0x3f790005`, wrote `0x3f790105`, read back `0x00390105`. macOS: read
  `0x00400005`, wrote `0x00400105` (clear bit 22 + set bit 8). In the
  monitor log the top byte counts up by one at each plug and each
  power-on, and bit 22 sets at plug and clears at the teardown. A sink
  loss of lock at 30 Hz did not set bit 22.
- atc-phy1 compared with the last values macOS left (`dp-test.sh
  phydiff`, table `tools/phy-run50-final.txt`): every cmd 12 PLL register
  matches. Differences:

| reg | Linux | macOS | note |
|---|---|---|---|
| +0x935c, +0x1935c | 0x4d3 | 0x200 | macOS writes 0x200 at plug (read 0 first); config-like, main candidate |
| +0x78 | 0x80020 | 0x20 | macOS read 0x2a, wrote 0x20 |
| +0x6c | 0x073c3002 | 0x07000002 | probably status |
| +0x120 [31:16] | 0x1553 | 0x1554 | never written by macOS; calibration? |
| +0x804 (AUS_COMMON_DIG_RCAL1) | 0x19 | 0x59 | read-only |
| +0x7034 | 0x19 | 0x18 | read-only |
| [39]+0x18 | 0x9 | 0x1 | read-only |

  Writing +0x935c/+0x1935c live is untested: macOS sets them during USB4
  link setup at plug, so it could reset the link.
- AUX path differs from macOS (credits/IFC) but the video path hops
  match apart from counter fields.

## Tools (in `tools/`)

- `dp-test.sh`: new subcommands `cnt` (hop counters), `watch` (W1C dpin0
  +4 once, then log changes of sink-side registers), `phydiff`.
- `bootargs-dpav.sh`: toggles the test boot args on the tbpcie+ entry
  only (`on`, `hdcp`, `av`, `off`). Run it after `install-tbpcie.sh`,
  because kernel-install rewrites the entry's args.
- `phy-run50-final.txt`: last value macOS left in each atc-phy1 [2]/[39]
  register it touched in run50 (excerpt).

## Questions for the trace agent

1. 0x2b video interface (intf 1): the DCP replies to group 1 cmd 33 at
   876.920 and 882.853, and the payload of cmd 22 at 882.849. What does the
   reply contain (OSObject keys)?
2. Does macOS send anything on 0x2b, 0x24 or 0x29 between 884.913 and
   886.4 that the decoder skipped (continuations, short frames)?
3. The "short" frames on 0x2b and 0x2d (for example 871.087 AP
   `0000000000000000 00000000 04000000 02000000`, DCP reply `...00540000
   04000000 0341434b`, 885.190 AP `05000000 04000000 04000000`): which
   layer are they, and what do they mean?
4. Does +0x7034 read 0x18 or 0x19 during the steady macOS picture? Does
   macOS touch +0x935c / +0x1935c after plug?

## Update 18:58: the teardown is fixed by opening the 0x2b video interface

- Boot args: `appledrm.enable_dpavctrl=1 appledrm.hdmi_audio=0
  appledrm.enable_hdcp=1 appledrm.av_video_open=1` (`bootargs-dpav.sh av`).
- At plug the DCP published the 0x2b video/audio pair (interfaces 1/3).
  80 ms later the AP's group 1 cmd 33 returned ret 0, `used_size` 1284,
  an OSObject dictionary (first key `AspectRatio`).
- The display powered on at 18:58:59 and **was not torn down**: no
  `IOAVVideoInterface terminated` / `HPD removed` for the rest of the run
  (checked over 5 minutes). Video packets ~5.9 M/s (5120x2160@29).
- The Dell showed the desktop. It still flickered and tore at times (less
  often than before), and after ~4 min it went black and stayed black.
  The DCP logged no event when that happened, so it was the sink losing
  lock again (blocker 2), not a DCP teardown.
- With the AV interface open, the 0x2d HDCP auth session (interface 7)
  now runs: DCP calls cmd 7 (we reply 1 in the third u64, as macOS does),
  cmd 0, cmd 1 (`ffffffff` at offset 16), then cmd 8 x2 (session close)
  10 s later, and starts again ~1.6 s after that (period ~11.6 s).
  HDCP is not implemented on the AP side, so it never completes. Whether
  these retries cause flicker is not yet known. The first attempt to
  correlate them failed: `dp-test.sh` turns `compact_trace` off on exit.
- Not yet tested: whether `enable_hdcp=1` is still needed now that the
  AV interface is open. Bisect it next, along with `enable_dpavctrl` and
  `hdmi_audio=0`.

### Next steps

1. Bisect the boot args (keep `av_video_open=1`).
2. Flicker and tearing: see whether flickers line up with the HDCP retries
   (with `compact_trace=1`); try replying 0 to HDCP cmd 7 so no auth runs;
   PHY `+0x935c`/`+0x1935c` = 0x200; a lower link rate; check the swap and
   vblank path for the tearing.
3. Make cmd 33 on the T6041 0x2b video interface the default (no module
   parameter), and serve 0x2b with real AV ops instead of the generic
   compact aux ops.
