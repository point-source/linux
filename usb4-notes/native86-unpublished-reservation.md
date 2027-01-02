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

The candidate is now installed alongside the existing kernels, with its guarded
one-shot controller and restore service. It has not yet booted. A new traced
preboot85 shutdown also passed: fresh 35/48/53 typed/graph coverage, a post-READY
source2/claim2 submitted frame, one normal monitor OFF, exactly one successful
display-release RPC (1.429167 ms), then stored success, route release and owner
clear with cookie2 retained as a watermark. All 192 observed buffer-loss counters
were zero, and capture/owned-child cleanup completed. The original three
negative teardown results remain recorded; this is no error-free-kernel claim.

Initramfs qualification SHA256:
`bf7a6438bd2899feb8c9a437429608a8461d87a032d7dbced4a9351d94b9ff71`.
New preboot OFF qualification SHA256:
`aa4199151858536de73e3cd6f190721e81b98013aa7394b3498861c69402fcba`.

The next step is one newly coordinated86 boot, followed by actual boot and
restoration verification, fresh live observer qualification, visible session
resume and a fresh display startup. Saved metadata does not qualify that runtime.

Native86 runtime behavior, physical cancellation under native contention and
general monitor compatibility remain unqualified. The running85 HDR control was preserved until that explicit traced preboot OFF.
The existing provenance hold and exclusion remain; no excluded source, Apple
binary, private key payload or new hardware description was used. No PR.
