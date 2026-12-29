# Prospective surface initialization: native67 validation

The unchanged #66 warm attachment allocated USB4 DP paths but never activated
the display source. Its result is recorded separately. It cannot test a
frame-producer change or explain the earlier first AV termination.

An independent exact-method witness found a software defect: encoding an
empty or subsequently rejected first flush eagerly consumed the initial
surface state. The next legitimate visible frame was submitted, but its
required initial flags were omitted. Replaying the rejected frame is
neither necessary nor permitted by this fix.

## Change and acceptance contract

Encoding now computes prospective initialization intent. The existing
continuations carry it through matrix setup, swap start and submit. Only
the corresponding parsed successful submit result can commit a false
initialization bit; an already true bit remains true. Empty encoding,
rejection, malformed/nonzero replies, unavailable submission capacity and
cancellation do not consume initialization state.

The shared scratch buffer also serves clear requests. Both writers now
describe its current purpose; submission captures that description and
the actual typed body metadata at the existing copy boundary. A clear
before copying cannot consume an earlier flush intent, while a clear
after copying cannot erase the already captured intent. This narrow
change does not repair every pre-existing shared-buffer/lifetime limit.

Two source-owned scalar events expose encoded and accepted-submission
metadata: device name, diagnostic sequence, initialization intent, flags,
visible plane count, submit ID/status and the actual initialization
commit. The sequence is diagnostic, not a wire epoch or ownership token.
Repeated keys remain ambiguous. Neither event establishes presentation.
No addresses, surface contents or raw payloads are logged.

The functional delta is confined to six existing Apple display files
plus two focused test fixtures. Configuration differs only in the build
version. All #66 clock, source-claim, IRQ, PHY and rate-policy code remains
identical, including the existing initial-ACK observation annotation.
There is no monitor or chain predicate in the producer fix.

## Completed validation

- The preserved original witness has two initialization-invariant
  failures and three passing controls. The next-new-frame/no-old-replay
  behavior is retained.
- The corrected source passes 235 kernel cases in 12 suites in an ARM64
  16 KiB guest with KASAN and lock checking. All 224 earlier cases and
  26,946 differential comparisons are retained. Eleven new cases use
  actual M4 wire containers and the real encoder/helpers.
- Twenty-two focused Rust cases exercise 12 verbatim method bodies and
  the actual continuation arms, including submission copying and ACK
  dispatch. Host/channel/transport leaves are explicitly modeled.
- Independent source/model review approved the exact list of 24 files in the overlay.
  A test-only compiler visibility warning was corrected; prior failed
  fixture/build evidence is preserved.
- Native source audits before and after compilation match 96,531 regular
  files and 102 symbolic links. The native build has exactly the four
  inherited non-display deprecation diagnostics, with no new warning.
- EFI/Image/notes checks, 4,938 signed modules and dependencies, the
  unchanged board, and 1,316 protected initramfs modules pass. Both Linux
  protection rules are byte-identical; native SPI/SPI-HID remain present.
- The first test of the exact native Image in a diskless, networkless VM
  passes all 16 typed targets, 14 graph roots, read-only control flags,
  five closed scalar events, two new event formats and five READY
  indications. BPF/QEMU exit0, empty stderr. No host probes ran.

Exact native artifacts, symbols and one private signing-key-bearing
build cache are preserved locally. The four maintainer WIP heads remain
unchanged from the aligned baseline. No PR is open.

## Intended hardware observation

The fresh attachment will wait for one positive local unlocked graphical
user and compositor, before creating the observation scope, tracer,
camera or relay attempt. The exact client and provenance are checked
again immediately before the actor. Timeout leaves the monitor off and
the test unconsumed. A client change at the end is recorded as a confound.

This user-desktop context differs from #66's cold greeter. Report the full
mode/depth/EOTF sequence and encoded/accepted initialization evidence;
do not attribute an AV-lifetime change to the producer fix across an
unmatched workload. Actual changing pixels require separate evidence.
Missing producer activity is unexercised, not a negative fix result.

The separate warm-admission, native-route ownership, fallback, suspend,
multi-output and cross-display production gates remain open. This
validation does not establish production readiness or all-display support.
