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
cases. The real production tunnel and dptxep C objects compiled cleanly against
native83 generated headers. A separate test-enabled tunnel object also compiled
cleanly; dependency files prove the actual tunnel-only source and both fixtures.
The earlier V2 fixture-local current/get_current compile collision and minimal V3
rename remain preserved. That C-only variant used an explicit test flag with
native KUNIT=m; it was not a linked Kconfig image or runtime proof.

The separate normal ARM64/QEMU configuration subsequently accepted the real
DRM/Rust/USB4/mux/KUnit stack. Its first link lacked the existing retirement
symbol apple_dart_retained_streams; normal visible CONFIG_APPLE_DART=y resolved
that dependency without a source/stub workaround. Two existing Rust lints
(unused_mut and an unfulfilled lint expectation) remain recorded, not suppressed.

Actual V3 execution of the exact apple-dcp-clock-host suite ran all 26 cases:
24 passed and two callback cases failed the shared tunnel_port==NULL assertion.
Those fixtures had directly called the release helper after withdrawal while
bypassing scanout drain; the production claim guard rejects that non-NULL port
before the RPC. V3 source, guest image, KTAP and failure evidence are preserved.
This was a fixture setup gap, not an identified production defect.

V4 changes only those two fixtures to use the real drained-claim path and removes
the now-unused direct test helper. Success expects one route release and cleared
service; replacement keeps ESTALE, zero route releases and replacement ownership.
The common assertion and all case registrations remain intact, and all three
production source/header files are byte-identical to V3.

Actual corrected V4 ARM64/QEMU execution of apple-dcp-clock-host: **26/26 passed**,
zero failures, skips, crashes or parser errors; runner returned0. All registered
cases ran. This is modeled Linux ownership/callback coverage: inline fixture
callbacks do not establish CRTC-held synchronous RPC safety or real ordered
AFK/firmware progress. Those contracts and native hardware behavior remain
unqualified; no receiver-regression fix or conformance claim follows.

A separate existing-suite check on the same V4 guest image is **not green**.
Exact apple-dcp-clock (28 cases) reported kernel totals26 passed and2 failed,
with runner1. Printk/serial loss removed individual records1 and2; the normal
parser reported24 pass,2 fail,2 crash labels and numbering errors. Those missing
records are not proof of kernel crashes, and the incomplete capture is not an
acceptable clean regression pass. Drop bursts include176 messages and additional
larger bursts; raw evidence is retained privately.

Two explicit failures are visible: dcp_private_set_reply_parity saw provider
count36 versus expected72; dcp_private_clock_return_after_replacement saw
physical count0 versus expected1 and a cache mismatch. The clock fixture is
unchanged from admitted e980, but whether these failures are pre-existing or
candidate-related remains unclassified. An exact e980 baseline comparison with
a larger guest log buffer is being prepared. The valid host-suite26/26 result
remains scoped to apple-dcp-clock-host; no claim covers all clock regressions
or native candidate readiness.

Source is based on exact native83 commit
e9805d8e7d06ce850f943408db450631b3fa4f6a. Production commit:
ba0ccac2c42545918a9add76c3c1a614fdbba4bc. Published V3 fixture commit:
62fd56ade5e855ba0fb48d235e60ca3db04258b9. Appended V4 fixture-only commit:
acfa98643cc40466c88ae83f74a7ea4018954532. History is retained on the owned experimental
branch usb4/display-release-after-drain-experimental-20261231; no amend or force.

The native/lab candidate remains unbuilt and uninstalled. Native prebuild
execution is held while the additional regression is classified; budget/recipe
planning can continue independently. No install, arm or reboot may precede
resolution of the current physical return control. No native84 selection,
hardware attempt or change to the active kernel occurred in this source/guest
validation and publication work.
