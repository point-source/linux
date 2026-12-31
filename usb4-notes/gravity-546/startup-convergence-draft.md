# Fresh HiFi-Bi startup convergence draft

Audience: For LLMs. Generic, experimental source change; no physical
qualification or standards-conformance result. Assisted-By: LLM.

A new aggregated USB4 link can start directly in HiFi-Bi. Its cached TMU mode
then matches the requested mode, so first-DP preparation correctly has no mode
promotion to perform. Configuration agreement does not establish that the initial
convergence interval has elapsed. USB3 Path Setup can also precede DP preparation.

The fresh HiFi-Bi branch of `tb_enable_tmu()` now returns an optional monotonic
deadline after `tb_switch_tmu_start_bi()` succeeds completely. The deadline is
50 ms after that return, conservatively later than the final handshake-enable
write. Failed, retained-mode, non-TSP and restoration paths do not arm it.

The deadline belongs to the current scan's stack. After upstream retimer scanning,
`tb_scan_port()` waits only the remaining interval, rounding sleep requests upward
and checking monotonic time again. It then creates any USB3 tunnel, publishes DP
resources and scans descendants. Enumeration work can consume the whole interval;
already established domains gain no sleep. No persistent router readiness state
or structure-layout change is introduced.

The domain mutex spans fresh scan and this gate. Queued DP hotplug processing and
userspace authorization use that same mutex. Thus neither can create a new path
through the child before the gate completes. Parent scan gates precede descendant
scans, covering new ancestors by scan order. The scan retains its existing PM
references while waiting. A gate only in DP preparation would miss USB3 activation.

The post-time completion comment is also narrowed: completing time posting is
separate from subsequent Time Sync Handshake convergence.

## Official basis

These references use the USB-IF November 2025 archive from the
[USB4 v2 publication](https://www.usb.org/document-library/usb4r-specification-v20)
and its [official archive](https://www.usb.org/sites/default/files/USB4%20Specification%20November%202025.zip).
Pages below give printed/PDF-ordinal page numbers.

- Connection Manager Guide 2.0, revision 1.2, section 7.4.3.1 step 4,
  page 81/81: initial TMU enable is followed by a 50 ms convergence interval
  before Path Setup. Section 7.4.3.4.1 step 3, page 83/83, separately gives
  HiFi-Bi's parent-before-child handshake-enable order.
- The Guide is informative (section 1.1, page 8/8). It directly describes PCIe
  host interfaces and says many flows apply more generally. This change follows
  its initial-path guidance; it is not a universal host-interface certificate.
- USB4 Specification 2.0 November 2025 CLEAN, section 7.5, page 349/393,
  requires the router to reach required accuracy within `tConvergeTime` after
  handshakes are enabled. Section 7.5.4 Table 7-13, page 352/396, gives a
  50 ms maximum. This does not guarantee immediate accuracy or demand an
  additional 50 ms once the initial interval has already elapsed.

Pinned source artifacts:

| Artifact | SHA-256 |
| --- | --- |
| Official November 2025 archive | `007fa225b7821938c7daf49bf51b913d10453cb7788d5ad776ba853970919cb3` |
| Connection Manager Guide PDF | `09f4441915eaeb421ed5314156534d61a350f8a5b8eb8a9c63f65b7fbd251d42` |
| Specification CLEAN PDF | `d2c27a35f5436559ba7e52448b873553434218544b2b8f160667bfd036ec024b` |

The Guide's existing cover/history date discrepancy is retained; archive
membership and hashes identify the supplied edition. No standards text or PDF
is redistributed here. Implementation inputs are generic source at
`bc72e494096b36d395d90db150063c12efaa5954` and those admitted official documents.

## Scope and validation limits

This change covers successful fresh OFF-to-HiFi-Bi startup during serialized
scan. It does not change TMU mode selection, register programming, TD ownership,
PM restoration, initial firmware discovery (`new_link=false`), firmware-path
adoption, or the existing warn-and-continue policy on TMU setup failure. A failed operation does not produce a deadline or get
reclassified as successful. Fail-closed admission requires a separate cleanup
and error-propagation contract.

The existing startup and held-TMU KUnit cases provide bounded regression checks;
they do not execute `tb_scan_port()` or prove the new gate's placement or elapsed
interval. No mirrored placement suite is added. KUnit-disabled ARM64 `tb.o` and `tmu.o` compile; ten focused existing
ARM64 QEMU test leaves pass. Source checkpatch reports no errors, warnings or
checks. The complete patch also has the generic new-file MAINTAINERS warning
for this notes file. Source review supplies the placement/locking argument. No native
build, installation, service action or hardware experiment belongs to this draft.

A deadline records elapsed setup time, not measured accuracy or clock lock.
Fresh Enhanced startup has separate CLx ordering requirements; retained CLx/ALPM,
live/multiple-DP changes and restoration are distinct. This change does not
establish provenance reset, broad compatibility, physical convergence or video.
