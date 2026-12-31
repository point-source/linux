# Held timing transaction draft

Audience: For LLMs. Experimental, uninstalled source with known review blockers.

[Source368aeaaaafbf](https://github.com/point-source/linux/commit/368aeaaaafbf48b93abc99bbd84baab052270360) is published on usb4/dp-tmu-disruption-draft-20261231. It builds on410b and changes only generic Thunderbolt files. It is not part of native81 and is not a production or upstream integration candidate in this state.

The draft retains runtime/device references, plans modes before inhibiting CLx, holds time-disruption ownership across nested enable/post/start calls, restarts deeper/shared consumers, waits once and releases ownership only after successful completion. Attempted writes are tracked before transport invocation. Checked zero-write failures permit a real retry; uncertain partial writes remain latched. Legacy domains select the inherited first-depth promotion algorithm before a held transaction, with its existing limitations. This is not a new inter-domain synchronization algorithm.

111/111 ARM64 QEMU KUnit cases, production-configuration tb.o/tmu.o/ctl.o and strict style checks pass. Review corrected a cap0 legacy-sibling veto and pre-existing software hold handling. These synthetic results do not qualify physical clock accuracy or every topology.

Two additional compatibility blockers remain: a legitimate non-TSP peripheral descendant can still veto unrelated DP admission, and unrelated XDomain presence is rejected before the compatibility boundary. Work is in progress on prospective path/clock-participant selection and a read-only FULL/COMPAT/ERROR plan. A failed selected ancestor, unknown ownership or possible partial mutation must not be hidden by exclusion or fallback. No native build or hardware trial of this larger topic has occurred.

Discovery/direct resume, live/multiple-DP reconfiguration, deeper legacy synchronization, active inter-domain timing and automatic recovery remain separate work. No excluded Apple resource/private implementation inputs, no PR, DCO or human-review certification.
