# Native84 rear-left HDR and wake preparation

Audience: For LLMs. Assisted-By: LLM. Experimental result, no PR.

A single temporary Mutter color-mode-1 request on the working rear-left link
returned success. The external DCP selected the same 5120×2160, 72 Hz timing
with 10-bit color and PQ EOTF 2. Fresh cached DRM state shows HDR static metadata,
BT.2020 RGB colorspace and good link status. An unedited camera frame confirms
picture after the mode-change blank. The monitor remains live in HDR. Neither
saved monitor profiles nor EDID overrides were changed.

The capture wrapper did not pass. Its final camera-message whitelist expected
an extra blank line after the two normal restoration messages. The actual two
lines match the admitted camera helper's source and the helper returned 0.
All owned children closed, but the failure cleanup did not pump the typed END
record or retain final graph-loss counters. The original failure is preserved;
no setter was repeated to obtain a different result. A separate functional
output classification records current HDR metadata, DCP mode and camera picture,
while keeping complete transition-trace qualification false. The camera record
has 367 contiguous sequence numbers and eight zero-byte error buffers; every
nonempty payload had JPEG boundary markers. No physical HDR badge or continuous
tear-free-video claim is made.

An independent awake-only RTC alarm check delivered one normal RTC_AF interface
word with clean helper completion and owned-alarm cleanup. Its initial wrapper
misclassified the device-name prefix and conditional wakeup statistics; that
failed result remains preserved. A new targeted alarm observation then captured
68 complete matching watchdog-IRQ frames, each reaching RTC_AF notification,
the hard-wake call, system-wakeup call and IRQ_HANDLED return. They form a short
1.53 ms burst from one userspace alarm request. The repeated-handler cause is
not established; it is not labelled a storm or driver defect. This supports the
awake hardware alarm and hard-wake path, not s2idle wake or display recovery.

Read-only smart-plug inspection also confirmed its standard countdown rule
service with an empty rule table. An awake countdown-expiry control and an
independent recovery prerequisite are being prepared before any sleep test.
No countdown has been armed and no sleep has occurred in these results.

Other displays/docks, shorter-dwell reverse port changes, retained-route sleep
and full upstream readiness remain open. Kernel source is unchanged at
805fd8e916a1a5abaca26e4a711c3786083dd4d2.
