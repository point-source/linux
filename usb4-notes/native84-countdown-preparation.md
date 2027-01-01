# Native84 independent power-removal preparation

Audience: For LLMs. Assisted-By: LLM. Experimental; no PR or conformance claim.
Kernel source remains805fd8e916a1a5abaca26e4a711c3786083dd4d2. No sleep, reboot,
cable move or saved-profile change occurred in this preparation.

Under fresh driver tracing, one normal python-kasa sequence created a disabled
15-second OFF rule, read it back and enabled that exact rule once. Remaining
time decreased; an independent later read confirmed relay OFF and USB4 empty.
No direct OFF or repeated countdown occurred. This supports autonomous plug-side
power removal; it does not prove CPU wake or successful s2idle.

The wrapper FAILED after zero: a transient reply failed its remaining parser.
The exact value is unknown because the raw reply was not saved. Cleanup's parser
failed too. A later read found the owned rule disabled with action0, delay0 and
remaining0: this HS103 changes the expired rule's delay. A new cleanup matched
its original ID/name and those terminal fields, deleted only that rule once,
and confirmed an empty table and relay OFF. Original failures are preserved.
Future helpers must save raw replies before parsing.

Typed capture exited0 with LIFE_END and empty diagnostics; recorded graph loss
counters were zero. Early closure captured source3 withdrawal0 but missed later
releaseDisplay, route-release and owner-clear spans. These remain unqualified;
the gap is explicit. Separate cleanup removed only the dead owner's trace
instance. Future actors must close the graph reader before changing its tracer
and removing the instance; the cleanup-order failure is retained.

A fresh same-port ON control is separately prepared with current OFF/PCI checks
and new typed/graph/camera readiness. Kernel ownership checks decide admission;
there is no forced teardown or driver RPC. The first such scope stopped before
power-on because the coordinator supplied a device-node path instead of the
required camera sysfs path: actioncount0, children0, clean closure. That input
error is preserved separately; the corrected new scope supplies the actual path.

Future sleep work needs a separately owned independent countdown, whose OFF
is not a CPU-wake guarantee. All seven Apple read-only guards, restored Linux
boot bundles and stock GRUB remain intact. Raw traces/images/private IDs stay
local. No kernel or complete monitor-compatibility claim follows from this work.
