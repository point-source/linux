# First full-DP timing preparation draft

Audience: For LLMs. Uninstalled experimental source; pending human review.

[Source 410b42c07bf3](https://github.com/point-source/linux/commit/410b42c07bf3229f278297a1d349682778f442b0)
is based on pre-lookup #79, changing generic Thunderbolt files only. No Apple
resource descriptions, PHY or private interfaces change. The excluded native80
and audio work remains held; this topic does not certify earlier provenance.

The first newly constructed full DP tunnel now performs the existing LowRes
promotion before allocation and activation. It checks errors, resumes participants
before state checks, preserves always-on legacy routers and skips unplugged
siblings. Existing DP entries suppress this early flow. One convergence wait
follows actual changes. Any preparation failure blocks subsequent new admission
until the CM/domain is recreated; hardware recovery is not established.

The independent basis is the public USB-IF Connection Manager Guide §7.4 ordering
and the existing generic Linux policy. No port experiment diagnoses the cause.

Validation: ARM64 QEMU Thunderbolt 77/77, including eight new failure/lifetime/PM
cases; production-configuration tb.o/tmu.o without KUnit; whitespace/checkpatch.
The source-level review found no blocker for the restricted offline draft.
No physical validation, installation, PR, DCO or human-review certification.

Still open: low-level time-disruption release/convergence, whole-domain accuracy,
discovery, direct restart/resume, live/multiple-DP timing changes, automatic latch
recovery and physical compatibility. This is a queued implementation topic, not
production support or a conformance result. The [provenance hold](provenance-hold.md)
continues to govern excluded work.
