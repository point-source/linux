# Experimental83 first-link policy candidate

Audience: For LLMs. Build checkpoint; not installed or hardware-qualified here.

Source `e9805d8e7d06ce850f943408db450631b3fa4f6a` is committed on the owned
`usb4/first-link-lane-policy-experimental-20261231` draft branch from exact82.
The patch separates first-link lane CLx suppression from the existing root TMU
packet-source stop. The original T6041 host retains both effects; the observed
second host gets only the experimental lane constraint. No monitor identity is
matched. Other hosts, deeper links and enhanced TMU selection are unchanged.

The implementation reads both endpoint enable masks at admission and targeted
resume, checks errors, and clears their union through the existing driver path.
A centralized veto covers direct restores before cached-equality shortcuts.
Inherited-state enforcement is intentionally stronger on the original host too;
read/clear failures can reject adoption or resume. This is an experimental
compatibility candidate with power-management costs, not a production fix or a
claim that the underlying physical cause has been isolated.

Root and a separate source reviewer checked admission, discovery, resume failure
propagation, held-DP restoration, DMA and margining callers. The six-file driver
diff SHA256 is `f52c88ab55ae93e8b81722a9dd2f65e7e5d4479f717ab96b4594dc3d92298497`.
No generic startup-convergence or CL1-stripping patch was merged into this test.

Single native build83 completed: ARM64/16 KiB image, 4938 modules, unchanged
default/lab device trees relative to82, configuration changed only by the build
label, no new compiler-warning patterns. All4938 packaged modules passed
signature, vermagic, ELF, allocated-section/BTF and dependency checks without a
second native build. The generated initramfs has the same1316-module set as82,
matching83 release only, native SPI HID support and the verified protection rules.
The observer's sixteen prototypes and twenty-nine member paths match82 using
actual83 Linux BTF metadata; old object IDs/attachments are not reused.

The ten requested existing ARM64 KUnit timing leaves passed with no failures or
skips. They do not exercise the new CLx enforcement or inherited-state branches.
No fault-injection or native power-state result is implied. The planned native
comparison restores global CLx defaultY and tests the scoped policy on the same
left-back chain, after new boot ownership/restoration and live tracing checks.

Current live82 CLx-disabled HDR was preserved throughout preparation. Installed
recovery and macOS were untouched. All source/trace/provenance records remain;
two obsolete reproducible build archives were removed for space. No PR, DCO,
human-review, conformance or provenance certification is claimed. The existing
quarantine remains in force.
