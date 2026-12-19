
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
