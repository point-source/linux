# Cancel unpublished DPTX reservations

Audience: For LLMs. Assisted-By: LLM.

Source commit `ac0aabaecaddf1f4e8cba7a5135cb0ba2c0a1411` fixes a Linux
availability problem in the experimental service dispatcher. A source offer
that encounters an existing native callback must close new native admission
while that callback drains. Previously this immediately set the permanent
tunnel dispatch tag. If the offer disappeared before ownership was published,
native display handling could remain blocked without an active tunnel.

The change separates a source-tagged, unpublished reservation from committed
sticky dispatch. A newer offer inherits only the transient gate. Cleanup may
open that gate only for the matching source and only while no sticky tag,
owner, watch, mux, tunnel port or retiring claim exists. Both native callback
counts must reach zero before sticky dispatch and owner publication complete
under the same link lock. The existing callback bodies and opt-in default are
unchanged; this adds no monitor, timing or board-specific rule.

The source-registry snapshot runs outside display locks. Sleep is sampled
under the lifecycle lock and checked again before cancellation, preserving
pending offers across a sleep race. Cancellation replays a deferred native
HPD edge or wakes Type-C waiters after releasing the HPD and link locks. It
does not request engine retirement while an older native callback may remain.

This deliberately does not clear committed sticky dispatch. A later callback
has no established wire epoch that would safely identify it as native after
a real tunnel claim. General native/tunnel/native handback remains open.

## Verification

The ordinary ARM64/QEMU clock and host suites passed **63/63**, comprising
clock32 and host31. All57 previous case names and the unchanged468 setter
wire/cache/canary comparisons remain. Six new cases exercise a blocked native
callback with cancellation/replacement, stale-offer worker cleanup, sleep
before and after the registry snapshot, the default false path, and actual
native retry with modeled GPIO/update/waiter leaves and no retirement kick.

The saved configuration retains normal PHY, DART, Rust, lock checking and
16KiB pages. Build, guest and parser returned0; all individual records were
present, with no skipped/crashed cases or matched kernel warning, panic,
lockdep or log-loss pattern. Image, configuration and nine source hashes were
unchanged during the guest run. The image predates the final Git commit label;
the tested C source bytes exactly match the committed source.

Canonical result SHA256:
`f34216af3831d8a9373503f4260826fbb93e3827775a05089d515d0494437bf0`.
Reviewed source patch SHA256:
`0362e5e17accec61f8369c91e76ab0b1a0ed9ca5c33f8b884fb91ee20f47e9e6`.

An earlier draft read sleep state without its required lifecycle lock. That
draft was rejected and preserved; the tested change fixes the lock contract.
No human-review or DCO claim is made.

The single native86 compilation completed successfully: one ordinary Kbuild,
all 4,938 raw modules, unchanged source inputs, configuration, DTBs, prior
installed kernels and seven Apple read-only guards. Logical85 predecessor
counter state was explicitly reconstructed in fresh scratch from completed
normal85 receipts and actual running notes because its standalone counter file
was not saved. Kbuild then advanced85 to86 once. The actual86 counter and
version header are now preserved; no override or dummy build was used.

The separate normal module package also completed: all 4,938 modules passed
AArch64 ELF, version, allocated-section/BTF, dependency and ordinary signature
verification against this kernel's public certificate. The package contains
no signing key. Raw modules, source, selected build artifacts and running85
installation remained unchanged. Module packaging does not install or boot it.

Saved Image/EFI and 16KiB configuration checks passed. The saved observer ABI
check passed all 53 named prototypes and 72 member contracts, covering 35 typed
functions, 47 graph functions and their 53-function union. An earlier check
stopped on a template incorrectly expecting a void cancellation return; the
source and actual BTF both specify bool. That failed attempt remains intact.
A fresh attempt changed only the expected return contract and passed the full
check, without reused numeric BTF IDs, offsets or old BPF objects.

Native build result SHA256:
`479e2cd1c7a95370e390b291f37df5552a123b78a3bf88e83edf04ea23f74a3b`.
Signed-module result SHA256:
`7c27e4b7035987d7e33622a822631f00f25caf6d8c60fe9c00482ff1e66126b1`.
Saved ABI result SHA256:
`a6653a41ace1fc4232314a32ae9090edb391e11ee759fdc70026a32d4b9ca82f`.

The initramfs generated successfully and passed the independent file-only
qualification: 1,316 exact signed modules, 37 dracut modules, 31 opaque firmware
files and 18 symlinks, seven early device records, three guard rules, and Linux
loader, library-cache and dependency closure. No inner firmware interpretation
or failed-producer exception was used. Generation and qualification each ran once.
The actual controller consumes the full saved86 ABI proof directly; inherited
old83-equality and separate-dispatch receipt assumptions were corrected rather
than fabricating obsolete fields.

The candidate was installed alongside the existing kernels with its guarded
one-shot controller and restore service. The traced preboot85 shutdown passed:
a fresh source2/claim2 submitted frame, one normal monitor OFF and one successful
display-release RPC, followed by stored success, route release and owner clear.
Negative teardown results remain recorded; this is no error-free-kernel claim.

Initramfs qualification SHA256:
`bf7a6438bd2899feb8c9a437429608a8461d87a032d7dbced4a9351d94b9ff71`.
New preboot OFF qualification SHA256:
`aa4199151858536de73e3cd6f190721e81b98013aa7394b3498861c69402fcba`.

## Native86 rear-left runtime

The single coordinated boot completed. Actual release, notes and BTF matched86;
both original Linux boot bundles were restored, the one-shot entry was consumed,
stock remained the default and all seven Apple read-only guards passed. The same
visible terminal session resumed. Automatic login is not evidence of physical
owner presence. No second boot or replay occurred.

A fresh OFF-only live preflight compiled and attached all35 typed functions;
47 graph names and the53-function union matched the saved contracts. It closed
with no action, diagnostics, reported loss or owned-child cleanup errors.

One new rear-left LG startup then accepted HBR3 x4 at the source and displayed
5120x2160 at71.99767Hz, RGB10, using the native384-byte EDID with valid checksums.
The first and final mode in that startup capture was SDR. Actual camera frames
showed a clear desktop. Source1/claim1/DCP1 ownership was observed; native callback
and cancellation entries were zero, so hardware cancellation under contention
was not exercised. The accepted source rate and sequential DPTX setters do not
constitute direct physical link measurement. Earlier transitional30/0 link state
was retained rather than interpreted as the final lane count.

A separate ordinary temporary compositor color change selected PQ/BT.2020 at
exactly the same72Hz RGB10 timing and layout. The DCP cache independently reported
EOTF2. Original camera frames showed both picture and the monitor's HDR badge.
The internal display and USB4/PCI topology remained unchanged. That capture made
no power, cable, EDID, profile or timing change. It supplies HDR evidence without
rewriting the original SDR startup receipt.

All owned observer, graph and camera children closed. Reported trace loss was
zero. The startup camera recorded699 buffers, with2 empty; the separate HDR
capture recorded385, with11 empty. Every nonempty frame decoded. Negative graph
returns and camera gaps remain in the evidence; these short captures do not
establish continuous stability or general compatibility.

| Closed evidence | SHA256 |
| --- | --- |
| Fresh live preflight |147c0368c5644a7ace22ad56d022cb8704a08e8b24f93a5c2fd30b1cf324dac4|
| Accepted rear-left startup |c66576150724aada348d05ee942ee2f8fbf33c65bf78a4463fa4cf794bcb936e|
| Independent startup review |c7aa8af1ad77572ad74ad490b3040a3fa99b82cb2874548269ae0357238fd9db|
| Current rear-left HDR output |3df88f438b0fecfcb075a4f48f03e206b6d636bb3720932c506488d7e05dac90|
| Independent HDR review |4a05dfb013d892e394e761f89152f1e2a1ed5fa4e80a024a9b89d4bad56860cb|

## Remaining port generalization

The shared driver and independent optional resource descriptions cover all three
hosts. Native86 has verified rear-left only. Earlier83 evidence showed each left
port could work individually, but switching ports in the same boot could fail
until returning to the original port. The current ownership changes are relevant
to that failure, but a fix is not yet established. Next is a newly traced rear-left
release, physical move to front-left, and fresh startup on the same86 boot.
Right-side display output and cross-port return still require actual testing.

General native/tunnel/native handback, native-contention cancellation on hardware,
simultaneous displays, wider sink/dock coverage and production compatibility remain
open. The independently prepared Type-C transition work has not yet compiled or
run and is not claimed as a hardware fix.

The existing provenance hold and exclusion remain; no excluded source, Apple
binary, private key payload or new hardware description was used. No PR.

## Rear86 teardown before the port move

A newly traced rear-left release completed on the same86 boot: fresh post-READY
source1/claim1/DCP1 frame sequence71/swap74, one normal monitor OFF, exactly one
successful display-release span (1,412,314ns), stored success, route release and
owner clear with claim watermark1 retained. All observed loss counters were zero,
owned children/tracing closed, and the internal display remained active while
USB4 and external video became inactive. Negative teardown results remain.

Qualified OFF SHA256:
a3c848f4339ab3a15cd8bcda851c5c97d39b405b95b1d51eecd8c9adf07996dc.
Independent actual review SHA256:
69a7e23fae19f36ff58eac48f3f138c088ffa7152c08f5537e82335e8e5f6609.

This verifies Linux teardown for this capture. The earlier cross-port failure
occurred after old ownership had already cleared, so it is not proof of repair.
Front-left move/startup and right-side validation remain pending.
