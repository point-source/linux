# Native87 Type-C transition build and saved validation

Audience: For LLMs. Assisted-By: LLM.

Source e26b424e8ba741c5b6846da8a26d661742ad2e52 checks role quiescence,
router OFF, orientation, mux and router acceptance before committing the cached
Type-C target. Failed transitions retain state for a later ordinary status retry;
reset and HPD-IRQ work are preserved. The change is generic and adds no monitor
identifier, clock adjustment, resource description or retry timer. The prior
ARM64/QEMU qualification passed all102 named cases, including all63 DCP cases.

A normal native87 build has now completed:4938 modules, all raw vermagics checked,
source tree verified before and after, both DTBs unchanged, and seven Apple
read-only guards plus protected repositories unchanged. Make took1620.241 seconds
with8 jobs and peak aggregate RSS3,221,110,784 bytes. The full actor closed in
1656.584 seconds with no remaining owned children. No compiler-cache archive was
created; one stable source/output workspace remains for subsequent iterations.

The effective native input is the96637-path committed e26 tree plus one separately
declared146-byte private lab DTS wrapper, SHA256
33d9ea1247ff442362ca537cb9d06f093304458b0a39a45c08fa9798c6811fe1.
It is the existing admitted native86 opt-in wrapper and is reproduced beside this
note for durable safekeeping. It is not claimed to be tracked in e26. The first
cold preparation omitted it; its make failed before generating a final kernel
header or advancing the real counter. Other preserved preflight failures concerned
staging permissions and normal GRUB warning-comment parsing. A new explicit
failed-workspace continuation bound the unchanged real86 counter and closed prior
state, supplied the exact wrapper, inherited normal HOME, and used ordinary Kbuild
to produce the first actual87. No counter reset/copy, dummy build, timestamp or
command-cache rewriting was used in that continuation. Failed scopes remain consumed.

Saved-image checks passed the AArch64 EFI/zboot payload,16KiB little-endian Image,
exact decompressed bytes and generated87 header. Fresh saved BTF resolved all53
required prototypes and72 named member contracts, with required35 typed/47 graph/
53 union. All12 optional Type-C/ACIO names have fresh BTF/symbol availability;
this is saved metadata, not live attachment or evidence those functions ran.

One offline module package also completed. All4938 modules passed standard
signature, AArch64 ELF/vermagic, allocated-section/BTF and dependency checks.
Only private package copies were stripped/signed; raw native inputs and the stable
lane were unchanged. The new package contains no private signing key or build
inputs. All owned processes closed before the shared activity lease returned.
A genuine gen_init_cpio tool was copied privately from the closed native output
under the same lease and a shared workspace lock, for the later confined initrd.

| Actual evidence | SHA256 |
| --- | --- |
| Closed native result |973b717320ff507d7f21a269288ad968d7ad53b44c58563dcbff6079c9b7fe85|
| Native completion |c425f731ed7ae2c70da8c40f32940ff19bf646777b387b4dea5e48b87addf0fb|
| Saved ABI qualification |00fb1103b5cbcfe233610682a9a57f5981800108358738e3379712ad8ca17504|
| Saved boot-image qualification |fa08d515e46cc6fe5e7dd5d396c8076e5d0f9170723682fde0ac779c9152421c|
| Closed module package |8ab08996ba3708abee9f957a6668636524be3f93a60ecb84fdbea6934a4b90d0|
| Signed module manifest |b2b94513c1f96a7d5081624a511ee01962776157a355e527a61f0e8dabeaca9e|

One confined initramfs generation completed successfully in8.936 seconds. An
independent file-only qualification then verified1316 selected signed modules,
37 dracut modules,31 regular firmware files and18 firmware symlinks, the early
character-device prefix, seven read-only guards, dependency and ELF-loader closure,
and the generated loader cache. It verified that no block-device nodes were
included and that normal combined listing and prefix skipping reproduced the
qualified main image. The resulting image is49,197,694 bytes, SHA256
3b0680567a6e195a8c08ca29e9bd39596688f3f796a94887e9cf0f549ea8ade3.
The closed producer result isafbd3b9139c7254774037ad72da6dcd105d6e8b03e90d0f3db700878f51f1266;
the qualification result isfea4f5e0e0844d666c0b8575fafed023eedd4c2fd2dd15664db28d38b422753c.
An initial qualifier attempt stopped before decoding because a staging-directory
name disagreed with its source predicate. A new narrower exact-directory predicate
accepted the genuine sealed producer recipe; the initramfs was not regenerated.

The running machine remains lab86 with the LG live on the right port. No native87
installation or reboot has occurred. The flat installer and restore path are being
reviewed before that next step; review found a file-mode issue under the restrictive
creation mask, which must be corrected before installation. Saved qualifications
do not claim live87 observer attachment, display success, native/tunnel/native
handback or broad monitor/dock compatibility.
The earlier same86-boot all-port controls remain their own evidence. No PR has
been opened. Excluded sources remain excluded; no human review, DCO or whole-history
provenance certification is asserted.
