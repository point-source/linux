# For Humans — native 59 result and remaining work

## Current status

The reviewed IRQ candidate booted once. The original Linux bundles were
restored, its temporary entry retired, and the distribution kernel remains
the default. Exact running notes, installed modules, board IRQ, input
initramfs, protection rules and all seven storage read-only guards pass.
The prior candidate and distribution fallback kernels remain available.

The automatic first observer failed during typed-probe parsing before
readiness or monitor power-on. Two missing if-body braces were corrected
in a fresh observer. A separate read-only native preflight loaded every
probe, emitted readiness, exited successfully and produced no stderr.
The failed scope was preserved and not restarted. No second boot occurred.

A new 22-second physical scope verified provenance, tools, saved profiles,
service masks, guards and observer readiness before one monitor power-on.
Function and typed tracing closed with zero dropped or overrun records.
The input thread ran once and reported unrecognized pending event 0x1,
then disabled its IRQ as designed. No status-request acknowledgment or
firmware IRQ notification occurred. This tests the unknown-event stop path;
it does not validate successful end-to-end HPD-IRQ delivery.

Native EDID contained three blocks with valid checksums. USB4 negotiated
two 20 Gb/s lanes in each direction. Firmware selected 5120x2160 at 72 Hz,
RGB10 SDR. A typed link snapshot returned rate 30 and lane count zero;
this is not counted as verification of a trained HBR3 four-lane pair.
A high/low/high HPD sequence and the short AV interface reset persisted.
Neither stable video nor HDR is claimed for this attachment.

The original camera subprocess returned immediately because its existing
helper deliberately rejects root execution. A separate same-owner user
capture completed with 92 valid JPEG frames and restored its prior format.
An inspected frame showed a black monitor. Changing physical test patterns
were not verified. The harness issue must stay separate from USB4 health.

The boot had one successful sleep with the monitor off and no suspend
failure. That is not an attached-monitor wake test. Trace time bases must
be aligned explicitly after sleep: the default typed timestamp includes
suspend while the function trace uses monotonic time. The event ordering
above is checked against the kernel journal and function trace.

## Build storage cleanup

Owner-authorized cleanup increased available root space from about
32 GiB to 125 GiB, with 615 MiB available on the Linux boot filesystem. It removed obsolete module staging trees, retired lab images,
duplicate packages, object files and disposable download/search caches.
Thirty-nine historical worktrees were retired after retaining their Git
revisions, staged and unstaged patches, configurations and extra sources.
Unique traces, source history, current tools and measurement records remain.

Desktop content indexing immediately regenerated gigabytes from the build
tree and used about 28 GiB of memory. A locally supported ignore marker now
excludes that source/build tree. After rebuilding the disposable index, its
cache was about 19 MiB and process memory about 51 MiB. The source files
remain unchanged and removing the marker reverses the exclusion.

The running candidate, immediate previous candidate and distribution
fallbacks are retained. A new read-only verifier checks the retained set,
original bundles, default boot state, IRQ resource and all protection rules.
The historical recursive verifier refers to intentionally retired build
artifacts and must not be used to repeat old controller actions. One current
compressed source/object cache remains local for incremental development;
it includes local module signing material and must never be published.
No Apple volume, partition layout or bootloader was modified.

## Ordered roadmap

1. Complete the input-event contract. Establish the meaning and permitted
   handling of pending event 0x1 from clean-room evidence before changing
   its acknowledgment policy. The current driver intentionally stops on it.
   Then test status notification with matching source, service and teardown.
   Do not interpret this unknown event as a status request by assumption.
2. Resolve the short AV reset and long-idle preparation failure. Preserve
   the failed AV-open hypothesis and earlier unsuccessful forwarding trial
   as contrary evidence. Compare callback-owned source-clock transitions,
   link-training replies and service lifetime using discriminating tests;
   change one causal condition at a time. Idle budget validation is fixed,
   but it does not establish a live link or repair clock sequencing.
3. Validate lifecycle behavior: connected boot, login handover, reconnect,
   suspend/resume, cancellation, failed training and compositor retry.
   Use short checks during iteration and longer runs after a relevant fix.
4. Establish interoperability across source rates and lane counts, multiple
   ports and machines, docks and independent displays. The present board
   clock resource covers one input; that is not generic hardware coverage.
   Dell tearing/blackouts and dock PCIe coexistence remain open. Dell is
   unavailable, so LG results cannot close those items.
5. Validate performance and color after basic link reliability: bandwidth
   accounting across every hop, admission and rollback, HDR metadata and
   color depth within actual sink/link limits. Prior LG 72 Hz HDR success
   is a demonstrated capability, not production-wide interoperability.
6. Reduce and review the patch series. Remove lab controls, one-event caps,
   monitor assumptions and obsolete code; retain focused regressions and
   maintainer-branch alignment. Separate generic fixes from platform WIP.
   Bindings, power/resource lifetime, maintainers and other hardware need
   review before production readiness. No pull request has been opened.

The goal remains standard-compliant support for arbitrary displays and
chains. This candidate is experimental, with known video and wake defects.
