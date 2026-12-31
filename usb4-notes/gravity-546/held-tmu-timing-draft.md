# Generic timing transaction and non-TSP startup draft

Audience: For LLMs. Experimental, uninstalled; physical qualification pending.

[Integrated sourcebc72e494096b](https://github.com/point-source/linux/commit/bc72e494096b36d395d90db150063c12efaa5954) is published on usb4/dp-tmu-disruption-draft-20261231. It builds on410b and changes only generic Thunderbolt files. It is separate from native81.

The transaction retains PM/device references, plans modes before inhibiting CLx, holds time disruption through nested enable/post/start calls, restarts deeper/shared consumers, waits once and releases ownership only after successful completion. Checked zero-write failures allow a real retry; uncertain writes stay latched.

Prospective DP endpoints and clock ancestors are required, including mandatory USB4 capability checks on no-change paths. Other routers stay conservatively affected unless explicit TSNS, OFF caches, no uncertainty, a qualified off-path leaf and disabled parent timing prove nonparticipation. USB3 upstream-only leaves qualify; downstream/DP/unqualified adapters stay checked. Legacy or inactive USB4 XDomain scope selects inherited first-depth behavior before mutation; active/unknown IDE/IDTR/IDTI roles remain unsupported. There is no fallback after possible mutation.

A separate startup audit found TSNS was ignored before normal clock programming. Real initialization now preserves unsupported peers OFF, inhibits only a valid USB4 parent's downstream timing and avoids unsupported child writes during startup/restore/removal. Direct programming APIs reject unsupported peers; failed rereads retain known protection. No new legacy-parent register algorithm is assumed.

Combined evidence:147/147 ARM64 QEMU KUnit leaves, zero failures/skips/errors; KUnit-disabled tb.o/tmu.o/ctl.o; strict style/whitespace. The complete suite ran once successfully after correcting an initial CLI invocation that selected zero tests; both receipts are retained. Root verified34 evidence-file hashes and8 source blobs against the exact clean tip. Bounded source reviews found no additional blocker within their selected scope. No host hardware ran these tests.

Conservative PCIe/unknown-peripheral rejection, deeper LowRes compatibility work, inherited legacy disruption behavior, cached no-change limits, discovery/direct resume, live/multiple-DP changes, active inter-domain timing and automatic recovery remain open. Neither a software flag nor a delay proves physical convergence or video. No native build or hardware test of this larger topic has occurred.

Native81 remains the smaller410b ordering experiment and optional independent lab resources. The current private80 left-back generic logs end in LowRes, making early promotion a useful next hypothesis if fresh-boot state agrees; this does not certify withdrawn80 resources or diagnose the failure. Broader provenance disclosures remain. No PR,DCO,human-review,universal-compatibility or conformance certification.
