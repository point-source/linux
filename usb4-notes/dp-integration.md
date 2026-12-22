# For Humans — USB4 timing and external display integration

Two independent review branches carry the reusable changes.

* **usb4/tmu-start** is based on Gravity WIP_270-thunderbolt at
  bfaa5a2ac960. Its touched files also match the four-branch integration
  baseline before applying the changes. The series handles time disruption
  errors and initializes a new bonded USB4 link entering HiFi-Bi from Off.
  No platform match, display identity, delay or live timing pulse is needed
  in this series. It leaves the CM choice of mode and the root interval
  policy alone.
* **usb4/dcp-modes** is based on Gravity bits/200-dcp at d6ebd54fbec7.
  It prefers exact pixel clocks, preserves external sync polarities,
  skips interlaced external entries that cannot yet be represented and
  filters unsafe physical color IDs before ranking. It keeps the virtual
  bootstrap choice separate.

The **usb4/dp-integration-lab** branch combines these changes with the
existing platform bring-up. It retains platform-specific route ownership,
PHY bypass and host timing policy. These dependencies still need separate
review. Neither review branch by itself brings up the entire display.

## What changed since the successful live test

The earlier same-boot comparison and monitor HDR confirmation are documented
in [the DP and USB4 review](dp-usb4-review.md). They used the experimental
sequence, manual routing and a temporary EDID override. Hardware validation
of the integrated changes is pending.

The lab now reprograms the downstream HiFi parameters on initial setup,
including after error recovery has cleared them. It removes the timing
experiment switch and the old post-enable pulse path. The uncompressed
test transport excludes DSC-required colors before ranking and needs a
real SDR choice. The opt-in HDR check uses advertised PQ, BT.2020 RGB,
Type 1 and a matching full-range RGB10 PQ preset on that timing. Firmware
preset selection does not establish transmission of arbitrary mastering
metadata.

A prior external display trace on the 26.6 layout identifies the AV
service at endpoint 0x2a and the transmitter at 0x2c. An EDID request
targeted group 1, command 7 on the AV service. Only fragments of the
return were available for this comparison. Linux previously started
the AV service at 0x28 and sent incoming 0x2a messages to the transmitter.
No AV service binding or EDID read was evident on the running test path.

The new candidate checks the external firmware layout and RTKit endpoint
availability. It dispatches incoming messages to the endpoint owner and
tracks compact service replacement so an old read cannot populate the
new service's cache. The existing compact request size limit remains.
Service startup, actual returned length and contents, and reconnect
behavior all need a hardware test.

## Offline validation

| Area | Evidence |
| --- | --- |
| TMU | The manager and TMU C code ran against in-memory configuration spaces. Of 2,880 combinations, 54 eligible new starts changed and 2,826 preserved their access sequence. Single and paired failures were injected at 31 USB4 v1 and 33 v2 operations. Single-failure retries, timeout, missing capabilities and stale settings were exercised. |
| Timing | Two captured tables preserved all 12 physical selections. Reversed pairs differing by exact clock or sync polarity resolved correctly. Interlaced variants were dropped. The rounded-clock fallback rejected multiple possible clocks. Polarity interpretation still needs wider hardware coverage. |
| Color | The lab parser passed 30 directed cases, 1,024 exclusion combinations and 343 sink capability combinations. The connector check passed 4,096 synthetic states including inactive paths. |
| EDID | 16 endpoint combinations and 2,448 mock response cases covered malformed sizes, stale replies, error handling and legacy versus compact limits. DRM validity and transport were mocked. An independent block checker rejected 2,048 single-bit corruptions and 48 malformed CTA boundaries. |

## Next hardware checks

1. Start detached with the test display manager inactive. Verify the new
   build and the unchanged rollback set. Arm passive configuration tracing.
2. On attachment, require a complete trace. Verify both gates close before
   posting, the downstream interval is 16 microseconds and the parent gate
   opens first. Check replies and correction progress separately.
3. Start with the same low-refresh control. Require an AV announcement
   on the new endpoint, empty firmware and debug overrides, a stable
   native EDID, correct size and checksums, and matching CTA and controller
   color capabilities. Do not synthesize missing blocks.
4. Only then lift the test cap. Check actual timing, color, compression,
   page flips, traffic, camera and monitor HDR indication. A changed
   native identity may need a new desktop profile.
5. Repeat attachment, swap sinks and test a dock before proposing the
   combined result. Verify loss of HDR on an SDR-only sink and absence
   of stale EDID. The earlier Dell line artifacts and blackouts remain
   unverified on the new code.

## Detach after the HDR control

On the experimental kernel, the host logged control channel shutdown
485 ms after logging router removal. The filtered kernel log contained
no controller, PCIe or IOMMU faults for the session. The router and
tunneled PCIe devices disappeared and all nine monitored power domains
reached suspended state.

After confirming physical removal, the test harness cleared its matching
EDID override and released the display route. The connector then reported
disconnected and disabled. The timing experiment and PHY bypass were off
and the desktop profiles were unchanged. This was a coordinated teardown.
Automatic hot removal and native EDID remain to be tested on the candidate.

## First detached boot of the native EDID candidate

The running kernel notes matched the private build containing the
endpoint and EDID cache changes. Installed files and rollback checks
passed. The external controller announced both transmitter ports on
0x2c. The external output was disconnected and disabled, the display
route was free, and the PHY bypass was off. Both firmware and connector
EDID overrides were empty. No external router was enumerated.

The display profiles matched the pre-reboot copies. The initial cap was
30 Hz. All six offline harness checks passed. The camera preflight
decoded 62 frames in two seconds and restored its prior settings.
The AV service on 0x2a and the EDID contents require an actual attachment.
