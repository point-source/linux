# Native73: interrupted modeset unwinds and reconnects

For Humans.

Normal73 boot preserves the72 timing fix: HiFi bidirectional synchronization
with the host packet source disabled, visible72Hz RGB10 SDR, valid native
EDID and closed zero-loss observers. Original Linux bundles, stock default,
retained rollback and seven Apple read-only guards passed.

The first disconnect trial missed the target: withdrawal finished before
the new mode request began. It reconnected successfully but did not exercise
the new notification path. It is excluded from the interrupted-mode proof.

The second fresh trial starts the ordinary modeset at function-trace
602.286943. Source loss begins602.487285, inside that modeset. Two AP22
device-not-responding notifications arrive603.128677 and603.639254. Each has
captured claim0, a noncurrent registered provider, closing-helper true and
dispatcher reply0. The helper is exercised while source loss is still
waiting for the modeset's HPD mutex, as intended.

The interrupted mode returns-EIO at603.642292, about1.355s after entry.
That failure is expected with the display physically removed. Original
withdrawal then succeeds in14.879ms. Only after that success does the
supervisor power on again. Fresh source preparation, physical clock, HPD
and mode establishment succeed. The kernel selects72Hz RGB10 PQ HDR, and
the camera confirms visible desktop video. The prior source is never
force-cleared, granted a new clock claim or sent an uncertain RPC again.

A subsequent normal30Hz SDR to72Hz PQ round trip also completes both kernel
modesets successfully. The display remains visible, but DRM link-status
staysBAD from the earlier fault. This remaining metadata issue is explicit:
the DRM atomic contract expects userspace to submitGOOD in its recovery
modeset; successful video alone does not clear the property. Source review
does not justify a blind driver GOOD write, especially in commit tail where
property locking can deadlock. Userspace requests and the advertised
transport type need further interop review.

The private DP path currently advertises the original HDMI-A connector.
That is mismatched metadata for the observed tunneled DP route, but its
causal relationship to the stale property is unproved. The callback-only
tunnel flag does not establish complete physical-HDMI route exclusion.
No speculative type change, property poke or unconditional GOOD reset is
included in73.

All completed manual scopes close with zero trace loss and restore camera
settings. This validates the observed source-loss notification/unwind case,
not universal compatibility or complete DRM health. Sleep/wake, other
ports/chains/displays and USB4v2 enhanced timing remain separate items.

[Source review diff](patches/native73-retired-source-notification.patch)
uses zero context and applies to its matching private72 integration base
with git apply --unidiff-zero. It is not a standalone upstream series.
No private trace, scene image or signing material is published.
