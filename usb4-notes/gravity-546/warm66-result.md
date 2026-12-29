# Unchanged kernel: warm attachment did not reach the display source

The controlled warm attachment used the unchanged native66 kernel and a
fresh, bounded OFF/ON observation. Both captures closed cleanly, with all
48 loss counters zero before and after capture. The local unlocked
graphical user and compositor stayed unchanged. Camera acquisition
completed; acquisition alone does not establish a visible picture.

USB4 discovered the display router and allocated fresh DP resources.
Video, AUX TX and AUX RX path programming completed, with both adapters
advertising HBR3 x4 capability. There was no subsequent observed source
prepare, ARM, requestDisplay, host CLOCK, host HPD, DPTX callback, runtime
IRQ, selected external mode or native EDID. The external output remained
inactive. Thus the source-clock and video comparisons were unexercised.
Allocated paths and advertised capabilities do not establish active video.

Exact Linux source inspection excludes a proposed shortcut explanation:
fresh successful DP activation normally starts the asynchronous DPRX
operation. The log shows fresh allocation rather than discovery of an
already active tunnel. It does not reveal the actual source-start guard
decision or prove delivery of a new source offer.

An earlier, separate failed withdrawal can retain the DCP service/watch;
the existing pending-start path deliberately refuses a new offer while
that service remains owned. This is a concrete candidate admission gate,
but the warm capture did not measure its current fields or the new
offer-to-claim decision. Earlier start/offer eligibility remains another
possibility. No retained ownership was forcibly cleared.

There is no matched warm-mode comparison with the cold first AV
termination: no warm mode was selected. This result does not identify
that termination's cause or establish whether a different clock policy
would help. Journal, function trace, typed-probe and camera clocks remain
separate throughout the analysis.

The next focused change addresses an independently demonstrated producer
initialization defect: empty or rejected encoding can consume initial
surface state before a submission is accepted. Its acceptance and
interleaving tests are separate from this warm result. It must not be
presented as a repair proved by this attachment. A future admission test
needs source-start eligibility, offer delivery, pending/service/watch
state and claim-result evidence, with fresh native observer validation.

The warm attempt is consumed. Original kernel programs and completed
records remain unchanged. Further tests require a new named scope;
neither a failed observation nor missing evidence authorizes replay.
