.. SPDX-License-Identifier: GPL-2.0

Experimental T6041 first-link policy
===================================

Audience: For LLMs.

This is an experimental source-only candidate based on installed82 source
2aa2724df0050b5851e09bf4c35ec9c53f0da6c2. It is not hardware validation or a
production support claim. No startup-convergence draft or CL1-stripping change
is included.

Scope and evidence
------------------

The existing Apple source-capability guard requires the independently recorded
Linux DT compatible ``apple,t6041-usb4-nhi``. Within that guard, the original
``389ac0000.cio/389f00000.nhi`` host keeps its first-link CLx veto and checked
root-TMU stop before child HiFi-Bi. The experimental
``381ac0000.cio/381f00000.nhi`` host receives the lane veto only. Other host
matches and deeper links receive no new constraints. The existing enhanced TMU
capability selection remains intact.

One same-image boot with the global CLx parameter disabled produced native EDID,
receiver completion, 72 Hz RGB10 SDR and normal 72 Hz PQ output on the second
host. One same-port warm reconnect also completed and restored PQ according to
the closed software capture; its camera review was still pending when this
candidate was prepared. The earlier default-CLx failure had exercised the held
LowRes-to-HiFi-Uni transaction successfully in software. Reboot/lifecycle reset,
lane power policy and resulting TMU policy remain coupled in this comparison.
This does not prove TMU mode alone or CLx transitions caused the difference.

Inputs are the admitted Gravity/Linux source, independently recorded Linux
device/compatible identities, and admitted USB-IF documents. No excluded Aurora,
held resource/audio/private-interface drafts or macOS filesystem supplied this
change. This does not certify historical provenance or contribution eligibility.

Admission and recovery
----------------------

The lane veto and root-source stop are independent first-link flags. A lane veto
blocks every nonzero low-level CLx enable request before cached-equality checks,
including DP and debugfs restores. Normal CM re-enable attempts skip the
forbidden request without expanding the root-stop selector.

During switch addition, CLx initialization precedes TMU initialization and
``device_add()``. A vetoed link reads both actual endpoint enable masks with
checked signed results, combines them, and uses the existing checked disable
operation. This handles downstream-only or inconsistent inherited state. The
platform veto keeps read/disable access available even with the global CLx
parameter disabled or ``QUIRK_NO_CLX`` present. No capability-probe failure is
treated as an observed zero. The cached mask is cleared only after both
endpoint writes succeed.

Resume repeats that targeted read/disable before TMU initialization because
firmware may have re-enabled CLx while the cached mask remains zero. A failure
returns through ``tb_switch_resume()``; the existing parent recursion marks the
child unplugged before CM tunnel cleanup/restoration. The root is outside the
first-link selector, so no generic CM root-resume error-flow change is needed.

This also strengthens inherited-state enforcement on the original vetoed host;
its successful cold-link decisions and root-stop scope are preserved. A stale
firmware setup may therefore experience a lane power-state configuration change,
and a read/clear error now rejects its adoption or resume. A stale
nonzero held-DP saved mask is rejected by the centralized enable veto and the
existing exact-restore check, rather than accepted by fabricating a zero cache.

Limits and focused review
-------------------------

The pre-existing ordinary CLx initialization path on unmatched routers, generic
warning-only TMU startup policy, and warn/ignore errors in DMA, margining and
other CLx re-enable callers are unchanged. These callers cannot turn CLx back
on for a vetoed first link. This patch does not implement recovery after an
uncertain partial endpoint write; admission/resume must fail at that barrier.
Successful writes use the existing configuration transactions, not a new
physical timing or lane-state readback guarantee.

Focused offline validation should cover upstream-only, downstream-only and
unequal inherited masks; either endpoint read failure; either disable write
failure without premature cache clearing; stale-zero recovery; and a nonzero
enable matching the cached mask. Check that the lane-only host retains the
root source, that the original host preserves checked root-stop ordering and
errors, and that unmatched/deeper and v2/v2 enhanced-mode cases stay unchanged.
The precise Apple identity/compatible guard also needs focused review.

Compile the changed ``apple.o``, ``clx.o``, ``switch.o`` and ``tb.o`` with the
production ARM64 configuration and Apple SoC/CIO PHY drivers built in. The parent
task owns production builds and focused validation; this source candidate has
not been installed or exercised on hardware. Do not credit the global-parameter
captures as executing this patch.
