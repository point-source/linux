# Native63 restricted EARLY-clock control — blocked before display setup

Native63 proves that the EARLY provider path called the physical CIO4 CLOCK
routine once and returned zero, after the initial acknowledgment and before
source preparation completed. It does **not** test whether EARLY versus
deferred CLOCK fixes video: the private dispatcher then returned `-ENOSYS` for
current-owned group 0 callback 26, changing the baseline response before the
required SET_LANES(0) anchor or any external mode appeared. Treat the clock
comparison as **untested**, not a clock negative.

This is the completed, consumed `first-clock` attempt from the verified lab63
boot, with `appledrm.tunnel_only=Y` and
`thunderbolt_apple.dp_clock_deferred=N`. Native source is `7a605598114d`; the
reviewed source/guest receipt remains the canonical
`clock63/validation/private-final-manifest.json` (199 cases, 10 suites). No
hardware action or source change was performed for this analysis.

The new63 boot, restoration, retained rollback, GRUB, notes/modules and all
seven Apple read-only guards passed verification. Both original Linux boot
bundles were restored and the temporary entry retired. No PR is open.

## Observed ordering

Times below are milliseconds relative to the typed `SOURCE_PREP` entry, all
from the same BPF monotonic clock. Requested source and current source were
both 1 throughout.

| Event | Relative ms | Observed result |
| --- | ---: | --- |
| SOURCE_PREP entry | 0.000000 | Port 5, current source 1 |
| ARM wrapper entry / return | 0.192149 / 0.216291 | Step ARM, return 0 |
| Initial acknowledgment return | 0.225541 | Return 1 |
| CLOCK_CONFIG entry | 0.226791 | Source armed; consumed/ready/IRQ 0 |
| Physical CIO4 CLOCK entry / return | 0.424582 / 1.053352 | HBR3 argument 1; return 0 |
| CLOCK_CONFIG return | 1.063204 | Consumed/ready/IRQ all 1; rate 8100, lanes 4 |
| SOURCE_PREP return | 1.065245 | Return 0; same source and flags |
| Group 0 callback 26 entry / return | 3.223025 / 3.234335 | 32-byte request/reply capacity; return -38 |

The physical routine lasted 628.770 microseconds. Its entry was 199.041
microseconds after the initial acknowledgment returned, and its return
preceded SOURCE_PREP return by 11.893 microseconds. Function graph
independently records the physical routine and callback. The optimized
initial-helper clone was intentionally not probed with an assumed ABI; its
nesting is source-backed. The directly observed boundary is PREP → ARM →
acknowledgment → CLOCK_CONFIG → physical CLOCK → successful PREP return. A
zero provider result and its flags establish execution of this path, not a
working main link or valid pixels.

The callback's admission helper returned captured claim 1, matching current
source/claim 1; the captured boundary retained that claim. The local DCP watch
was not yet ready, while the NHI source had become ready. That staging is not
evidence of a failed physical CLOCK operation. There was no SET_LANES(0)
callback, external mode, runtime source IRQ acknowledgment or notification in
the bounded capture. Initial acknowledgment count was one. No end-to-end IRQ
or video claim is warranted.

## First observed divergence from baseline

In the GPL/MIT Linux baseline `4478fc6fbbff`, `dptxport_call()` handles an
unknown group 0 index by copying at most the smaller request/reply size,
clearing the first four reply bytes when present, and returning 0. This
fallback itself performs no generic PHY operation or link-cache mutation.
Native62 logged that fallback for callback 26 and subsequently reached a
display mode.

Native63 instead reaches `dptxep-tunnel-only.c`'s default `-ENOSYS` return.
The typed entry/exit proves this happened for a positively admitted current
claim. The unchanged AFK compact-call source propagates a nonzero handler
result into the reply descriptor status; full reply bytes were not traced
here. Observer `retcode=-1` is an unavailable-field sentinel, not a decoded
reply word. Callback 26's purpose remains unknown. Restoring only the
stateless bounded response parity under the captured-current-claim checks is
the next control; no semantic name or extra PHY action follows from this
observation.

## Capture quality and final state

Both boot and runtime traces closed normally with all 48 before and 48 after
per-CPU overrun/commit-overrun/drop counters zero; runtime typed stderr was
empty. Boot recording ended at its deadline. The direct USB4 router remained
present at 20 Gb/s × 2 in each direction; its authorization value remained 0.
The internal display was active, the external display inactive, with no EDID
captured. These are topology and scanout facts, not proof of a usable DP
stream.

The camera helper ran for 12 seconds as the user with primary group `video`;
first bytes and a live child were recorded before the relay actor. All 362
sequential frame headers (0–361, no gaps) matched their bounded payloads, and
all JPEGs decoded at 1280×720. Header arrival span was 12.019975 seconds.
Every payload contained an end marker; 0–31 trailing bytes were retained as
capture payload tails rather than interpreted as image content. Representative
frames from the start, the CLOCK interval, and later capture were inspected
locally: the external panel remained dark, with its own on-screen menu visible
in later frames; no desktop was visible in those inspected frames. This is a
representative optical observation, not an exhaustive pixel-transition
classifier. Camera frames and private inspection artifacts must not be
published or staged.

Kernel journal `_SOURCE_MONOTONIC_TIMESTAMP` was not subtracted from typed
times. Camera-header spans are reported within their own recorded domain;
before-actor ordering comes from the explicit first-bytes/live-child marker.
No cross-clock protocol latency is inferred.

The next useful experiment is a fresh restricted EARLY control with
current-owner callback-26 response parity restored, retaining all tunnel
ownership/teardown checks. Only after that control reaches the zero-lane
anchor and a mode can a matching deferred-CLOCK run isolate placement as the
variable. Native63 is consumed and must not be rerun.

The corrected control will audit all existing stateless response branches,
including opaque defaults and non-Neo group1 behavior, with actual legacy
versus private dispatch as the differential oracle. It will remain EARLY;
no deferred-clock conclusion follows from this blocked capture.
