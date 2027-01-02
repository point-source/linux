# Native85 service-dispatch build and preboot control

Audience: For LLMs. Assisted-By: LLM.

The native ARM64 build of3378ee0e9c21ea0933da3624884292a71c22bb87 completed
once as7.3.9-dp-lab85-16k+ #85. Its full source tree was checked against the
committed candidate; the only configuration change from84 is LOCALVERSION.
Normal Kbuild consumed counter84 to85, without a forced build version or retry.
The new workspace caused broad recompilation; nice15/eight jobs completed in
1670.375seconds. All4938 raw modules have the expected vermagic. Standard and
private lab device trees are byte-identical to84. Main/83/84/85 source HEAD,
index and status checks are unchanged. The intentional old84 overlay was
preserved rather than falsely described as a clean worktree.

New saved-file identities:

| Artifact | SHA256 |
| --- | --- |
| Config |477ad07a7065f3ce26f0bfa801efc7f91c696dc24f409965b5a15d75dc314965|
| Native EFI |194a01824117e91113c6b7c6f7ce99934621befc53217c98580a67aaa2d565d3|
| Kernel notes |3ab239794d1a588a9c8de54bd8c432be0ebe0ab28b7a3f7ced257283fe188393|
| Kernel BTF |8f050fa4a9d701a74aa4e59556e9a2e6579d2799c4bec1aeb9cddfc2f23cf477|
| Qualified initramfs |51e2fe35ef9a3f570eed82c63a747d625e7ba5ea9e8ed14b00f137c1ef550aaa|

The EFI/16KiB little-endian Image checks pass, including exact decoded zboot
payload and padding. Saved BTF resolves all50 existing required prototypes and
the two new cross-translation-unit dispatch helpers; no old numeric type IDs
or access offsets are reused. Same-translation-unit helpers are recorded as
optional because normal compiler/link optimization may remove their symbols.
These saved checks do not establish live attachability or firmware acceptance.

A separate normal copy/strip/sign/package stage verified all4938 modules,
including their existing allocated sections/BTF, AArch64 format, signatures,
vermagic and dependencies. Original source/raw modules/selected archives stayed
unchanged. Signing uses the existing opaque key through the standard tool;
no key payload was inspected or published. Selected raw modules, compressed
vmlinux, images, metadata and opaque build inputs were retained privately.
A second full build cache was deliberately omitted to limit disk use.

The new initramfs generator returned0/generatedtrue in its confined Linux
namespace. Final independent file checks passed: exact1316 signed85 modules,
37 dracut components,31 opaque firmware files/18 symlinks, dependency/runtime
Linux ELF/cache closure, three guard rules, seven-entry character prefix,
zero block nodes, exact prefix/main concatenation and normal skipcpio/listing.
The real ldconfig succeeded with the qualified canonical cache. No previous
failed-producer exception or diagnostic prediction was used. Opaque firmware
inputs were copied by the established container workflow; their inner payloads
were not decompressed or interpreted.

New85 payloads, module tree and restoration service are installed. The actual
machine still runs84 at this checkpoint; no85 boot or display result is claimed.
Original Linux bundles and stock/no-next GRUB were preserved through staging.
One earlier known84 HDR transient retained a failed systemd status despite
having no PID/job/cgroup. Its status was saved, then only that dead transient's
failed status was cleared; original failed capture/evidence stayed unchanged.
The initial stage precondition rejection made no85 staging/install mutation.

Current84 control was checked before the boot transition. Passive observations
of a static desktop initially captured only internal frames, so both stayed
unknown for external ownership. A distinct ordinary temporary-window case
captured14 actual external frame-time snapshots matching source5/claim5/DCP1,
ready/current service and left-back topology. Cached5120x2160@72 PQ/BT2020
remained active. The window requested the external output but its initial map
reported internal before fullscreen placement; no final UI-placement claim or
new physical HDR-badge claim follows. The kernel snapshots qualify ownership
independently of that UI-placement detail.

A new owned84 preboot OFF then ran once after16 actual typed/lifetime READY
records and zero graph loss. Its complete raw span shows one releaseDisplay
RPC returning0 in1.413190ms, later stored result0, route release0, then owner
clear with source/service/watch/port/retiring0 and cookie5 retained as a claim
watermark. Two earlier owner attempts returned EBUSY while scanout drained;
there was no extra firmware release RPC or power request. All48 final graph
loss counters are0; typed END/child return0/empty diagnostics/cleanup passed.
USB4 remote devices disappeared and the internal CRTC remained active.
Private reviewed OFF proof SHA256:
1d0d1889b05c6bc7a14df0225f633d137fc69b3a9804bcdac19bb52a8ac5f2ff.
Earlier gaps/failures remain preserved, without retroactive qualification.

The next action is the separately warned once-only85 boot, restoration/guard
verification and fresh live85 observer qualification before the first LG ON.
No physical owner presence,85 runtime success, arbitrary monitor/dock coverage,
upstream readiness, human review or DCO is asserted. The provenance hold remains
unchanged. macOS partitions remain read-only and untouched. No PR is opened.
