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


## Clean baseline classification and final V5 combined result

This update resolves the pending clock classification above. A separate clean
exact-e980 source/control, using the same normal configuration and a 4MiB log
buffer, ran all28 original clock cases:26 passed and the same2 failed. All28
individual records were present, with no loss, crash or parser error. Those two
signatures predate this candidate. The clean failing baseline, V4's incomplete
serial capture and every earlier V3/V4 attempt remain preserved privately.

V5 changes only the two affected original clock-fixture bodies. The replacement
case clears idle_pending under link_lock before its before-snapshot, selecting
the intended provider/change_claim path while retaining physical_calls==1 and
the unchanged-cache assertion. Setter parity keeps all468 wire/cache/canary
comparisons: six valid sizes per side give36 zero-lane pairs; the legacy path
prepares all36 and the seeded private idle-shutdown path prepares0. Its expected
provider total is therefore36, with source accounting recorded in the fixture.
Global seed, all other cases and every registration are unchanged. These are
fixture corrections, not an identified production driver fix.

The single final normal ARM64/QEMU guest used exact filter apple-dcp-clock* and
log_buf_len=4M: **54/54 passed**, comprising apple-dcp-clock-host26/26 and
apple-dcp-clock28/28. Build and runner returned0; all54 individual KTAP records
were present, with zero fail/skip/crash/parser errors, no printk loss and no
matched kernel WARNING/BUG/Oops/panic/lockdep pattern. Source, image and config
were unchanged after that run. Normal visible APPLE_DART=y remains accepted;
the two existing Rust lints remain retained, without source workaround or
warning suppression. This resolves the modeled clock-test gate only.

V5 clock-fixture-only commit: 805fd8e916a1a5abaca26e4a711c3786083dd4d2, appended after
acfa98643cc40466c88ae83f74a7ea4018954532. Production3files and the V4 host fixture
are byte-identical. Full candidate patch SHA256:
1198f91fb7040b223fc718247c0ae67b98db47dc9663780949a20f5d3de3488a.

| Final source path | SHA256 |
| --- | --- |
| drivers/gpu/drm/apple/dptxep-tunnel-only.c | 1dec8dbe3936c9965eeea12f08492ba75a2bfbfffa39df47f61afec3c75a5afb |
| drivers/gpu/drm/apple/dptxep.h | 1be56a9a20bc1920fe2a2df56722895052dfbd527f3453e32eea124602a614cf |
| drivers/gpu/drm/apple/tests/dcp-clock-host-test.c | 26ff2ece01aa5d3a7440a736398e1496c9fc37bca063ea0b08ff9d7e518e5307 |
| drivers/gpu/drm/apple/tests/dcp-clock-test.c | f340bffac097c450be3e266cba52646f1397eb7033bf0babb48a21b06e4488cc |
| drivers/gpu/drm/apple/tunnel.c | 7ded406595c94202475df3bcf13dd977e6265d8a4c5f5376a36275f3cdacc504 |

| Final guest artifact | SHA256 |
| --- | --- |
| Image.gz | 191e501feaedc76424593b99db97901010fbd5cc58ba95138ed62b0e320073f4 |
| Normal .config | 46e6dfdc3869ad7647f9f413068f4bc6b9176fea0e4989aaf2af99acd93f441f |
| Complete KTAP | 98e98873f5b10e87737e06a3aaefff7aacbbf7dae3b406e1c4d1820bbaa4cb05 |
| Parsed results | c605e5bcadc31f758ce1e0efaf029c10ac946e0bd0294e21fb2fc958aeb60d82 |

CRTC-held synchronous RPC, real ordered AFK/firmware progress, releaseDisplay
support at this phase, physical cross-port recovery and native readiness remain
unqualified. The native/lab candidate is still unbuilt and uninstalled. Native
prebuild remains unexecuted pending separate actor review, approved budget/recipe
and final pinned source; that planning can proceed independently. No install,
arm or reboot before the pending physical return control resolves. Installed83,
its boot history and all hardware remain unchanged. No PR, amend or force.


## Completed uninstalled native84 build

This update supersedes the earlier unbuilt/prebuild-pending snapshot. The one
approved native build completed successfully, with process exit0. Compilation
finished in193.418s for release7.3.9-dp-lab84-16k+ from unchanged published source
805fd8e916a1a5abaca26e4a711c3786083dd4d2. All4,938 raw modules were built and
checked for the expected native84 vermagic. The existing device-tree outputs
remain unchanged; this candidate changes no device-tree source.

The native84 attempt and counter are CONSUMED; replay/retry is forbidden. The
protected main and active83 source HEADs, indexes and clean-status digests match
their prebuild receipts. The running host remains83. No install, arm, reboot,
observer, relay or cable action occurred; the physical return control and port
position question remain pending. The coordinator's fresh postbuild host/guard check passed again: the exact83
identity, restored original boot bundles, stock/no-next boot state, recovery and
services checks, and all seven read-only guards. Main source status is clean.
This verifies preservation of the running83 setup, not native84 runtime behavior.

| Native compile artifact | SHA256 |
| --- | --- |
| Image | be169e357b5ee72c21fda4cebb75512e3385dbf8802a45f32d7fb17e47e932fe |
| .config | 3fe92e8303b0898c4d1161bf19f0d7cd6bcd850017927fbb5a7bfd85a3239d4f |
| kernel.notes | 73c9fd5389a06ce7259e86eb79c03b48af785018de7927ac2af8598410ab37d3 |
| kernel.BTF | 6b231cbac984e724200ac62e2faef35ae6c8c5a90513e2120d56c8823f3a72af |

The final V5 ARM64/QEMU modeled clock result remains54/54 and distinct from this
native compilation result. Offline static ABI review completed against the actual saved native84 artifacts:
all50 required text symbols/prototypes are present and existing signatures match83;
62 member paths were measured. This is not ABI identity: dptx_loss_watch grew from
144 to152 bytes, with clock_closing moving136→144 and clock_ready138→146. The two
new display-release fields and helper functions were resolved. Future84 tooling
must use fresh84 BTF/types/offsets; no83 BPF object or hard-coded offset reuse.
No tool emission, compile, attachment, live84 verifier or READY occurred in that
review. It qualifies offline metadata only.
Packaging and initrd work remain offline planning only; no packaged, booted,
runtime-good, monitor-fix or deployment-readiness claim follows. CRTC-held ordered AFK/firmware
progress and physical cross-port recovery remain unqualified. Source and all
previous failed test records remain preserved. No PR or source change.


## Completed offline native84 signed-module package

The one offline module stage completed successfully, process exit0. All4,938
native84 modules passed qualification, including4,938 PKCS7 verifications and
4,938 dependency entries. The closed file inventory contains4,954 files with no
symlinks or key files. Module manifest SHA256:
90283021135716f02d7e9fe642e84c40f7f1d1b5de358d2cdb802f3543b2484e.

The stage used the existing completed source 805fd8e916a1a5abaca26e4a711c3786083dd4d2
and release7.3.9-dp-lab84-16k+. Raw inputs and retained source remained unchanged;
no Make/native rebuild occurred and native counter84 stayed unchanged. This
module-stage attempt is CONSUMED with retry forbidden; it must not be rerun.
The poststage identity/guard metadata still matches running83 with all seven
read-only guards. No initrd, installation, service, arm, reboot, relay or other
hardware action occurred. The physical-position question and unstarted83 return
control remain pending.

Only module qualification and its measured hashes have been filled in the
unsealed rollout template. Initramfs and deployable-image hashes remain empty,
all execution/runtime gates stay false, and namespace/initrd feasibility work
is still in progress. No packaged boot image, runtime-good, monitor-fix or
deployment-readiness claim follows. The earlier54/54 modeled guest and offline
static ABI results retain their separate limits, including changed watch layout
and fresh84-BTF tooling after a separately authorized actual84 boot. No PR or
source change; no private input or raw data is published here.


## Native84 boot files qualified; current83 physical control still pending

The saved native84 EFI file passed AA64 PE32+/EFI and16KiB Image checks. Its
zstd payload equals the saved Image plus expected zero padding; source binding
comes from the closed805fd8 build receipt. EFI SHA256:
a1a3f00da550a4f09eb712fc03570795712912180189f327a42aa3f8120e032d.

The successful confined initrd4 generation closed return0 in8.395s without a
native rebuild. Full file qualification then passed on the unchanged saved image:
1316 signed84 modules matching the qualified83 footprint,37 dracut modules,
31 opaque firmware files/18 symlinks, three pinned guard rules, seven early
entries with the five required character devices, no block nodes and no vendor
firmware target payload. Component/combined listings, exact prefix concatenation,
actual skipcpio equality, root ownership, module dependency closure and native
SPI/HID presence passed. Initrd SHA256:
213e67f72c89ea2fa1a99ce709105cc0627998708b3a4d08f9593925a6cab66c.
The file is49,198,291 bytes. Its qualification adapter SHA256:
e11609f4078b4db1d053a789d598347b3dbc3fc49f12579e36c42121271a66aa.

The fresh loader cache retains the same118 SONAME/ABI entries and109 library
payloads as qualified83; paths canonicalize through the merged usr tree.
All library bytes match the pinned Linux inputs. The final audit inventories229
ordinary Linux ELFs and closes112 executable-root dependency contexts. It uses
per-root loaded identity, breadth-first direct dependency registration and
direct-only RUNPATH; actual objects have zero RPATH and35 RUNPATH records.
Shared-library inventory is not a claim of standalone library loadability.
Firmware stays opaque and excluded before ELF inspection. No native boot,
runtime dlopen or firmware-progress result is implied.

All failed generation and qualifier attempts remain preserved and consumed.
Earlier generators stopped on missing confined tools/helper inputs, then on an
old-cache equality assumption. A first full qualifier rejected43 generic DRM
extras; successful initrd4 omits exactly those extras while retaining all1316
required modules and dependencies. Later file-checker corrections model systemd's
executable-root private-library context and handle an absent diagnostic string
in final bookkeeping. No rejected image or failed producer receipt was relabeled
as success: final qualification uses the actually successful initrd4 producer.

Actual BLS serialization preserves storage/platform options, resolves the absent
tuned key explicitly and fits1142 option bytes/40 tokens/16 masks. Including128
loader bytes and NUL uses1271/2048, leaving777 bytes. Current83 restoration stays
enabled; only the future84 entry masks it, with the new84 restorer unmasked.

The experimental source tip remains805fd8, with its previously recorded54/54
ARM64 guest result and completed signed4938-module package. Native84 is still
uninstalled and unbooted. Current83 original bundles/stock selection and all seven
Apple read-only guards passed fresh verification after packaging. The current83
physical socket/return control remains unresolved; no new observer, relay, sleep
or reboot was dispatched by this preparation. New84 first-ON and separate83
preboot-OFF source packets are preparations, with actual boot/live qualification,
authority and readiness still unqualified. No receiver-recovery, CRTC/AFK progress,
full compatibility, provenance certification or PR claim is made.


## Same83 original-port return control: recovery observed

The direct LG returned from left-back to its original front-left on the same83
boot, without sleep or reboot. A fresh source5 at the expected front-left host
accepted8100x4; clock-ready/IRQ and wire rate30/lanes4 replies succeeded. Native
384-byte EDID/checksums, first external DCP5120x2160@72 with color78, active PQ
metadata and linkGOOD were observed. The private camera recording shows video.

This distinguishes recovery on the original port from the preceding failed
cross-port activation. Either port previously worked when first used on its own
boot, and same-port warm reconnects worked. The new control supports investigating
a retained original-port firmware binding; it does not prove the releaseDisplay
candidate fixes that state or establish a private firmware contract.

The actual move used a newly scoped live observer after the earlier observer
closed cleanly. The between-observer gap, earlier single OFF/old-owner retirement
and new timely move acknowledgement remain distinct. No OFF or capture was
replayed. The new ON actor closed successfully with exactly one ON, empty cleanup
and no reported typed/graph loss. Camera index contains937 contiguous sequence
records, no malformed nonempty JPEG, but16 V4L2-error zero-byte buffers retained;
no flawless continuous-camera or physical HDR-badge claim is made.

A separately scoped preboot83 capture then observed one fresh OFF and source5
route/watch/service retirement, closing cleanly without reported loss. This
provides new evidence for the pending native84 rollout; no old OFF receipt is
reused. All native84 file qualifications and source805fd8 remain unchanged. Native84
is still unbooted; installation/one-shot selection and a single warned reboot
remain governed by the reviewed new scope and preserved Linux recovery. No PR.
