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

The single private native86 compilation is now running. Its build-only scope
does not install, reboot or operate the display. The older84 cache remains
unchanged. Because the standalone85 counter file was not saved, logical85
counter state is explicitly reconstructed in fresh scratch from the completed
normal85 receipts and actual running85 kernel notes. One ordinary Kbuild then
advances85 to86; no version override or dummy85 build is used. The actual86
counter file will be saved. This records build-state continuity, not recovery
of a nonexistent saved file.

Native86 runtime behavior, physical cancellation under native contention and
general monitor compatibility remain unqualified. Running85 HDR stays live.
The existing provenance hold and exclusion remain; no excluded source, Apple
binary, private key payload or new hardware description was used. No PR.
