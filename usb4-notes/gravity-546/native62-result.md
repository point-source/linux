# Native62: AV transaction exercised, first interface termination unchanged

The private AV 0:22 experiment reached its intended boundary and completed
once with current source/claim/publication ownership. It did **not** prevent
the first AV interface termination or restore sustained display output.
This rules out this particular scalar transaction at this anchor as a
sufficient fix; it does not establish the method's meaning or necessity.

The single new boot and automatic restore/record/test units completed.
Running notes, installed artifacts, retained rollback, GRUB, both original
Linux boot bundles, seven Apple read-only guards, IRQ tree, protected
initramfs, helper masks, saved profiles and empty EDID overrides passed
matching verification. The scope is consumed; no repeat attachment or boot
was used to obtain this result. No PR is open.

## Matched comparison with native61

Both captures selected the same first external mode: 5120×2160 at 72 Hz,
849250 kHz, RGB10, colorimetry 9, EOTF 0 (SDR). The saved HDR profile is not
evidence that HDR activated in either trial.

All intervals in this table use only `_SOURCE_MONOTONIC_TIMESTAMP` from the
same boot's saved kernel journal. “Termination” means the first firmware
`IOAVVideoInterface terminated` message, not a demonstrated whole-DCP crash.

| Interval | Native61 | Native62 |
| --- | ---: | ---: |
| First select_mode → termination | 1.339555 s | 1.340291 s |
| First video publication → termination | 1.491119 s | 1.494317 s |
| Publication → first select_mode | 0.151564 s | 0.154026 s |
| First select_mode → clock warning | 0.292422 s | 0.291875 s |
| First termination → replacement video publication | 2.264251 s | 2.258935 s |

The first row's exact endpoints are 68.595015→69.934570 s on 61 and
72.051475→73.391766 s on 62. The difference is +0.000736 s, not an observed
recovery improvement. The earlier ~1.339727 baseline used a different
journal clock field; consistently comparing the source timestamp gives
1.339555 s. One matched trial per build cannot establish performance bounds.

The same 24 MHz versus 424625056 video-clock warning remains. Earlier working
native 50/56 trials also emitted that warning: it is a negative-control
limitation, not proof of the failure's cause, a missing PLL or a specific
clock fix.

## AV request, ownership and reports

The continuous typed/ABI observer records one helper call, one guarded 0:22
request and one normal transport reply. Source, claim and generation are 1
at entry and exit; attempted advances 0→1; helper returns 1. Interface and
request tag match the actual incoming category 2/group 0/command 22 reply.
Its declared data length is 48 bytes, observed word16 is 0 and word32 is 2.
No observer association error or second 0:22 request occurred. Following
replacement publication, only the unchanged 1:33 properties request appears;
the once-per-boot AV trial does not replay.

Using only typed monotonic timestamps:

- The guarded API took 359.984 µs; incoming reply preceded API return by 2 µs.
- Helper entry followed successful IOMFB power-on return by 4.019 µs; the
  helper itself took 365.461 µs and returned before the first atomic modeset.
- Both 1:33 requests returned 0 with observed used_size 1516. Their ninth
  output-pad argument remains explicitly unobserved (-1), not inferred 0.

The known category 0/group 2/command 0 reports contain a 64-byte service header
and 48-byte data body. Each row below occurred on both video interface 1 and
audio interface 3; times are video-report delays after the API return.
These words have no established semantic names.

| Data u32 at 16 | Data u32 at 32 | Delay |
| --- | ---: | ---: |
|0xe0115100 | 0 | 208.834 ms |
|0xe0115101 | 0 | 287.822 ms |
|0xe0115000 | 1 | 290.105 ms |
|0xe0115001 | 1 | 329.760 ms |

The paired audio report follows its video partner by 1.709–69.786 µs.
Video teardown still follows the last video report by 1.014700 s.
The owned run48 decoded reference has the same (0xe0115000,1) pair, followed
by (0xe0115000,0); other audio RPC completions are interleaved. Native62's
full report train therefore differs from that reference. Matching one pair
is not evidence of successful display activation; neither word is treated
as errno or a success flag. Native61 did not have this report observer, so
absence of a native61 report record is not evidence that reports were absent.

The source journal's AV-trial log and the typed/ftrace record differ in
absolute origin by about 0.241 s on 62. That is an observed clock-domain
offset, not a protocol delay. No interval here subtracts a journal source
timestamp from a typed/ftrace timestamp; the wire/API timing above is
entirely within the typed clock domain.

## IRQ, USB4 and final display state

Both scopes have one accepted initial acknowledgment and three IRQ ACKs,
three current-owner DPTX notifications and three RPC returns 0. Positive
source/claim and service ownership match throughout those deliveries.
Both have empty typed stderr, five preflight READY lines and zero recorded
trace overruns/drops. The first termination persists with normal IRQ
maintenance; this comparison does not support blaming a missing second IRQ.

Both later log unrecognized DP input event 0x1, disable the input IRQ and
withdraw the DP OUT resource. It occurs 13.553680 s after the first
termination on 61 and 13.423987 s after it on 62, so it cannot explain that
earlier termination. It remains a separate unresolved recovery/lifecycle
issue. The 62 typed trace also sees that later input event without a
subsequent ACK; the 61 function graph/journal retain it even though it is absent from that
late portion of the typed log.

Both final USB4 snapshots retain the direct router at 20.0 Gb/s×2 lanes in
each direction with the same topology and authorization state. DP IN/OUT
advertise 8100 Mb/s×4 capability; this capability/accounting metadata alone
does not prove a successfully trained active DP link. Preserved USB4 router
connectivity is not preserved display video.

Both end-of-scope EDID dumps are empty. The scope samples show the initial
active external CRTC, loss of its EDID after termination, then replacement
HPD with BAD link status and no second power-on/modeset. The current owner
snapshot has the internal display active and external display inactive/BAD.
The in-scope camera attempt returned 2 with zero bytes. The owner separately
verified 92 valid later camera frames and a black view; scene images are
private and are not included here. No optical/HDR success is claimed.

## Consequence

Keep this result as an exercised negative experiment. There is no evidence
to promote the unknown AV method as the reset fix. The next isolated
implementation experiment can use the queued lifecycle/clock work, with
matched timing, color and normal IRQ maintenance, while retaining the
working-build clock-warning negative control. This analysis changed no
source, probe, flag, device, power or boot state.

Sources: local `first-irq/{summary.json,typed.log,trace,kernel.jsonl,state.jsonl,usb4.json}`,
`owner.json`, the matching native61 capture, and owned run48's decoded
reference/transaction review. All displayed values are known scalar or
relative timing metadata; no serials, boot IDs, payload blobs or images
are included.
