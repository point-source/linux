# For Humans — USB4 display implementation roadmap

The target is automatic DisplayPort over USB4 through ordinary Linux
display APIs. Monitor selection must follow capabilities and topology.
The current experimental platform opt-in covers the first input on one
tested Apple machine and port. It is a starting point for broader
hardware support.

The generic integration is based on Gravity 7c954ab42ec3. A fresh
comparison with the maintainer's four WIP topics still matches the
chosen integration parents. USB, SPMI Type-C and Thunderbolt match
commit IDs. The ATC commits have identical trees and different IDs.

| Boundary | Evidence available | Remaining decision |
| --- | --- | --- |
| Direct stream | Native EDID, HBR3 x4, 72 Hz RGB10 PQ and changing pixels on an earlier private kernel | Validate the exact integration on supported physical hardware |
| First preparation | A long awake blank reproduces the failure before mode selection | Observe sink power, AUX and training |
| Mode and frame lifetime | Physical rejection of a final-low modeset, plus guest coverage of stream changes and pending frames | Check complete ownership and frame handling on hardware |
| Bandwidth allocation | Guest coverage of rounded grants, rejected requests and changed capacity | Validate a real shared path and changing allocations |
| Client recovery | Video can return with inherited BAD status | Complete the recovery policy with an ordinary compositor |
| Startup and color | Native startup and a separate PQ selection were measured | Validate native identity, saved layout and general metadata |

1. Reconcile source architecture before physical validation. The frame
   path includes f991733a488c for swap lifetime, 334d802ca093 for active
   stream state, e49e6beb403c for admission and 6063161613ec for failed
   swap start. The grant path includes 06999f988831, 84d713f9f456 and
   32386735526b. A source check found six of these seven core patches
   do not apply directly to the older physical-test tree.
   Build the validation candidate from the complete reviewed integration,
   accounting for platform differences explicitly.
   Apple SPI and SPI-HID source matches the older working source.
   That comparison does not establish boot or input operation on the
   new integration. Verify configuration, shared board includes,
   boot files and rollback before testing hardware.

2. Resolve first preparation independently of later recovery. A failure
   reproduced without system suspend and preceded mode selection.
   The source clock guard passed, while successful and failed runs
   shared the recorded transmitter-handler bytes. The current display
   source has no DRM AUX/DPCD transaction interface for this route.
   Its EDID service and auxiliary-service tests do not fill that gap.
   Use the [wake capture agenda](capture-wake.md) to distinguish an
   omitted activation, an unresponsive sink and failed training.
   Success means first preparation and a completed frame after the
   long blank on the retained source. A reconnect alone cannot
   establish that result.

3. Finish recovery and startup through ordinary display interfaces.
   A link failure must preserve the panel and the correct scanout
   references while allowing a valid new source. The [DRM contract]
   expects an atomic client to re-probe and retry BAD with GOOD.
   It also allows a driver to recover a link internally. Choose a
   coherent recovery policy and preserve actual failure reporting.
   A local compositor proposal only resets BAD on an already planned
   enable. It does not schedule a BAD-only retry.
   Validate native sink identity, boot-attached startup, hotplug and
   the greeter handover without an EDID override or product-specific
   helper. A stale saved profile is separate from mode validity.

4. Extend the evidence across capabilities and topology. Cover supported
   lower bandwidth and HBR3, retraining, an independent display, a
   dock and concurrent data traffic. Follow with detach/reattach,
   boot-attached and system sleep. Each test should resolve a named
   uncertainty. Use brief event-based checks unless a change gives
   a specific reason for a longer stability run. Existing independent
   display tearing and dropouts remain unresolved.

5. Keep the feature scope explicit. Current HDR accepts a restricted
   RGB10 PQ preset and does not transport arbitrary mastering or
   content-light metadata. An HDR badge cannot prove those values.
   The uncompressed budget code can account for 12-bit formats but
   has not established 12-bit HDR output. General HDR, DSC, MST,
   4:2:0-only timings and broader VRR need their own capability and
   transport work. They remain part of the broader goal. A first
   series can accurately describe its supported uncompressed SST path.

6. Review and submit separate generic Thunderbolt, Apple platform/PHY,
   DRM and client topics after validation. Extend host inputs and
   routes from verified wiring and clock support. Keep lab interfaces
   out of production support. Use the proven built-in DRM configuration
   unless the existing modular-link limitation is separately addressed.
   Tie physical evidence to the exact submitted source.

The [wake notes](wake.md) retain the timing evidence and guest results.
The [USB4 specification and Connection Manager Guide][usb4] provide the
protocol and allocation references. No result here establishes USB4
or DisplayPort conformance.

[DRM contract]: https://docs.kernel.org/gpu/drm-kms.html#standard-connector-properties
[usb4]: https://www.usb.org/document-library/usb4r-specification-v20
