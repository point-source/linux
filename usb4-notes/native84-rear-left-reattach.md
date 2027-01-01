# Native84 rear-left reattachment after front-left release

Audience: For LLMs. Assisted-By: LLM. Experimental native result; no PR.

On the same native84 boot, a fresh rear-left attachment restored visible
5120×2160 output at 72 Hz, 10-bit SDR over an accepted HBR3 four-lane link.
The preceding working front-left display had been withdrawn and released
through the new normal established-display teardown path. No kernel reboot,
manual clock pulse, PHY bypass, EDID override or forced mode was used.

The second front-left shutdown independently observed one releaseDisplay call
returning 0 in about 1.43 ms, followed by stored result 0, mux release 0 and
clearing of service, watch, retirement marker and port. The old claim cookie
remained the intended generation watermark. Its bounded capture closed cleanly
with no typed diagnostics or reported graph loss.

The planned timed cable-move window expired. Primary coordination delayed the
prompt, and the actual owner reply arrived after the old observer ended. The
physical move time is unknown. Those timed records remain unqualified and
unchanged. A separate current-position case retained that gap explicitly, used
the actual reported rear-left position, and established a fresh powered-off
baseline and new typed, graph and camera readiness before one normal ON.
This is a rear-left reattachment control, not a complete timed physical-move
capture. The powered-off dwell was longer than planned, so this result alone
does not isolate the patch as the sole cause of improvement.

The new source and claim were observed on the expected rear-left NHI, with no
foreign host path. Driver replies agreed on HBR3 and four lanes. Native EDID was
384 bytes with valid checksums. The first external DCP mode was 5120×2160 at
72 Hz, 10-bit SDR; cached link status was good and HDR metadata was absent.
An unedited camera frame shows desktop wallpaper and the monitor's Thunderbolt
OSD. Its 702 frame sequence numbers were contiguous, with 13 zero-byte UVC error
buffers retained; every nonempty payload had JPEG boundary markers. This does
not establish continuous tear-free video or perfect camera delivery.

The successful case used the nominal 22-second observation, without its inactive
fallback. All owned children returned 0, capture cleanup completed and reported
graph loss was zero. No selected captured Linux driver message matched the
error, timeout, fault or stall patterns. The LG remained live on rear-left.

This advances the port-switching case that remained pending on native83.
Controlled shorter-dwell switching, reverse direction, other displays/docks,
HDR reconfiguration and retained-route sleep/wake remain separate checks. A
new temporary HDR control is being prepared; no HDR pass is implied here.

Kernel source: 805fd8e916a1a5abaca26e4a711c3786083dd4d2.
