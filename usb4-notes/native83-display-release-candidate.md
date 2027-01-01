# Established tunnel display-release candidate

Audience: For LLMs. Assisted-By: LLM. Experimental work; no production, conformance,
human-review or hardware-fix claim. No PR.

Identical native83 images have produced native EDID and 5120x2160 at approximately
72 Hz, RGB10 SDR and PQ HDR on either left laptop port when used first after a
fresh boot. Same-port power cycles also work. Cross-port moves have failed in
both directions before receiver-capability completion, despite successful new
host source/provider/clock/HPD replies. On the latest move, old host ownership
and route had retired more than 109 seconds before the new claim. Those facts
weaken a simple old Linux-owner overlap explanation but do not identify a
firmware, physical-link or timebase cause. A return-to-original-port control
remains pending reconciliation of the actual physical setup.

Current teardown performs HPD withdrawal and drains scanout before releasing the
old mux/source. The candidate additionally makes the existing releaseDisplay API
call once after that drain and before relinquishing the old route. This is a
firmware-lifetime hypothesis, not an assertion that the DP or USB4 standard
requires that vendor API or that it resolves the observed failure. It changes no
monitor-specific policy, protocol command, link rate, lane budget or timing delay.

The old watch remains referenced and owned across the call. An attempted marker
and provisional result precede the RPC; the final result is sticky. Timeout,
error or owner replacement cannot trigger a second ambiguous call or release a
replacement's route. A later route-deselect failure does not replay a successful
display release. The existing pre-HPD release path shares the exactly-once helper.

Source review caught a phase-dependent closing-reply gap in the first draft.
Revision2 adds a narrow logical-reply permission for the exact current closing
watch/service/claim only while its established release is in flight. All three
phase checks use the same predicate. Attempt/result publication and callback
reads use link_lock; the RPC runs outside that spinlock. Existing bounded closing
replies are reused without granting a live clock/provider claim or changing
setter decoding, malformed/unknown-event rejection or teardown ownership checks.
Late callbacks after final error/timeout publication remain rejected.

All 16 baseline host cases remain registered, with six release and four callback
cases drafted. Independent LLM source review found no material blocker to bounded
object compilation. These are 26 drafted cases, not executed test passes. The
CRTC-held synchronous RPC and real ordered AFK/firmware progress remain unqualified;
inline modeled callbacks cannot establish that contract. The source candidate is
separate from the generic root-TMU error-result fix and is not installed in83.

Three isolated C object checks completed cleanly using native83 generated headers
and the saved GCC architecture/include/warning flags: production tunnel.o,
production dptxep.o, and a separately named test-enabled tunnel object. All returned
zero with no diagnostics. Dependency files prove that dptxep-tunnel-only.c and
both clock fixture files were compiled in their real translation-unit context.
The test variant adds only CONFIG_DRM_APPLE_KUNIT_TEST=1 while native KUNIT=m
and generated configuration remain unchanged. These are C/API checks, not a
valid linked Kconfig image or runtime test results.

The first test-enabled compile exposed a fixture-local current/get_current macro
collision. V3 renames only that local identifier and its single use; production
bytes are unchanged. The original failure was retained, and the newly named V3
check passed without weakening compiler warnings or rebuilding the production
objects. No claim is made that the 26 cases have executed.

Experimental source is based on exact native83 commit
e9805d8e7d06ce850f943408db450631b3fa4f6a. Production commit:
ba0ccac2c42545918a9add76c3c1a614fdbba4bc. Separate fixture commit:
62fd56ade5e855ba0fb48d235e60ca3db04258b9. Both are on the owned experimental branch
usb4/display-release-after-drain-experimental-20261231.

Normal Kconfig accepted the separate offline ARM64/QEMU guest configuration.
The first guest link failed because apple_dart_retained_streams was unavailable
in that configuration. The normal fragment now adds visible APPLE_DART=y, and
the offline rebuild is IN PROGRESS at this checkpoint. No QEMU boot or actual
fixture execution has occurred. This does not qualify the CRTC-held synchronous
RPC or real ordered AFK/firmware progress. The native/lab candidate
kernel remains unbuilt and uninstalled. No native84 selection, production image,
reboot, hardware attempt or change to the active kernel follows from these source
and object checks.
