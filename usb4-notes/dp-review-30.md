# For LLMs — independent review of Apple USB4 display tunneling

Snapshot of 2026-12-21. The owner wants reliable upstream Linux support across displays, docks
and host ports. Review the implementation and the diagnosis independently.
The Dell U4021QW still has intermittent blackouts and thin horizontal
black lines. A brief picture, a successful modeset or advancing packet
counters are insufficient acceptance criteria. No fix is claimed.

## Where to start

These are different trees in [point-source/linux](https://github.com/point-source/linux).

| Revision | Role |
| --- | --- |
| [7219a76bfe2c](https://github.com/point-source/linux/commit/7219a76bfe2c8176fb96c00ce69e0bdbf32f7f1e) | Last pre-review notes on `usb4/cio4-dp-route-lab`. Read [measurements](dp-tunnel-selection.md) including the final live observation, and [analysis](tools/review-live.py). |
| [6dfbd52ee179](https://github.com/point-source/linux/commit/6dfbd52ee1796796656a66ba7ff0ca4bc96accc5) | Public counterpart of the #30 guarded pending-event reader. Review with `drivers/thunderbolt/apple.c`, `tb.c`, `tunnel.c`, `drivers/phy/apple/atc.c` and `drivers/gpu/drm/apple/{dptxep,iomfb}.c`. |
| [b68f0125809b](https://github.com/point-source/linux/blob/b68f0125809b9fc80528a17f43e9e6c93a9d9800/usb4-notes/cio4-gravity.md) | Separate `usb4/cio4-dp-gravity-lab` integration with the maintainer's four WIP branches. Read prerequisites. Clock path uses standalone CIO4. All 48 Thunderbolt KUnit tests passed in three QEMU variants, including two outputs sharing a dock. No physical validation of this base. |
| [626580d97773](https://github.com/point-source/linux/commit/626580d97773c41465dc4194f74f2569155f2026) | Separate bandwidth accounting candidate. Its objective is mode availability. Stable video remains an independent requirement. |

The actual system runs Gravity on T6041 j614c, private Linux lab build
30, release `7.3.0-tbpcie+`, revision
`3f9ed4bed7f2b5c63b6fbfeedb153e7d7395f9b6`. Never boot a public tree on
this machine. The lab and integration branches differ considerably.
Check port selection, lane and clock assumptions, HPD ownership and
lifetime management before proposing any upstream changes. The lab has
a fixed controller, DP input 5 and four-lane HBR2/HBR3 guards. Keep
those guards during review. Hard-coded board routing, raw connection
words, per-display policies and diagnostic parameters need separation
from generic driver behavior.

## Three outcomes to explain

1. **Startup.** On a direct front-left connection, one guarded preparation
   and one software HPD request led to 31 autonomous interface terminations
   and a sustained 32nd attempt after 210.324 s from the first assertion.
   Each termination occurred 1.002–1.004 s after the last authentication
   service announcement. The same announcements occur on successful
   starts. No causal link to authentication has been demonstrated.
2. **Live video loss.** The operator reports loss and return of the
   picture even after startup. At native 29.995 Hz the camera detected
   a reversal of the test pattern. Subsequent blackouts continued
   without a controller hotplug or mode change. See the final measurement
   for a simultaneous check of brightness, framebuffer IDs and packet
   counters on this same connection.
3. **Thin horizontal lines.** The owner sees these even when blackouts
   are infrequent. Camera resolution and exposure cannot reliably
   identify a one-row defect on a 2160-row display. Avoid assuming
   conventional scanout tearing or a shared cause with the blackouts.

During the final passive check the camera saw eight bracketed dark
intervals on the desktop, six lasting about 1.4–1.5 seconds. Video
ingress continued in each interval. There were no sampled framebuffer
ID changes. The desktop was uncontrolled, so verify the limitations
in the final section of the measurements before drawing conclusions.

## What the comparisons constrain

- The direct path is host DP IN 5 to router 1 DP OUT 10 on Thunderbolt 3,
  bonded 2 × 20 Gb/s each direction, DP HBR3 ×4. Linux left PCIe
  unauthorized. No dock or physical HDMI was in this test. The lab
  reuses the HDMI-named DRM connector for the tunnel.
- The known-good direct macOS run 51 used the same cable and display.
  It had zero dark samples in three native 60/30/60 Hz gray windows,
  matching Linux timing, totals, full-range 10-bit RGB, DSC off and VRR
  off. PCIe authorization, clock initialization and camera settings
  differed. Docked run 50 has a different topology.
- On Linux the 60 Hz 10/8/10-bit series had roughly 30, 40 and 54 s
  of darkness per 56.8 s window. Depth alone did not reliably help.
  A direct LG reached a higher estimated payload on a different router.
  Neither comparison excludes rate-sensitive or clocking faults.
- On build 29, 17 of 29 qualifying dark episodes at native 60 Hz
  returned to light without movement of four sampled AUX counters.
  Arrival at the router cannot verify content, clock reconstruction
  or downstream receiver synchronization.
- On build 30 the pending mask first changed from 0 to 2 about 16–66 ms
  before the first DCP assertion log. It also read 2 during verified
  picture delivery. A latched bit can hide later events. The first-IRQ
  timestamp is from another boot. Initial arming writes back pending
  bits. No events were acknowledged or forwarded after arming. Do
  not infer the meaning of bit 1 from timing.
- The first connected sample triggered restoration of the advertised
  rate and HPD support overrides and disabled compact tracing before
  the first teardown. Later retries lack equivalent callback coverage.
  See the independent review follow-up in the measurements for the
  direct reference, cadence comparison and faster camera test.
- The Apple DRM frame CRC callback in this lab source reports constant
  zero. The host exposes no standard DRM AUX device for this path.
  DCP shutdown status messages and DPRX capability completion do not
  establish continuous receiver lock. No time-aligned receiver status
  was identified in the available direct run 51 trace.

## Requested independent review

First audit the measuring points. Verify what the selected HopIDs count,
the clock and adapter preparation order, the reported versus programmed
link parameters, and whether event ownership changes on teardown. Check
if bypassing the physical PHY callbacks leaves software reporting success
without programming a required equivalent for the tunneled path.

Then rank falsifiable explanations for live blackouts separately from
startup and line artifacts. Identify the cheapest observation that would
distinguish source corruption, packet timing or loss, clock recovery and
receiver loss of sync. Look for a supported way to observe lane lock,
alignment and stream sync through the controller. Report missing
observability explicitly. A new trace should specify channels, controls
and expected outcomes before asking the owner to change systems.

One **untested** alternative is HBR3/HBR2/HBR3 at identical 5120 × 2160,
29.995 Hz, 347 MHz, 5280 × 2191, 10-bit RGB on four lanes. The estimated
10.41 Gb/s fits either payload budget. Build 30 has no clean live
downshift switch for this route. A display-driver rate answer alone
would leave the tunnel capability and clock preparation inconsistent.
No rate patch, boot or reconnect has been performed. If justified later,
use matched fresh attachments, confirm negotiated common caps and clock
choice, repeat controls for attachment variability and assess startup
separately. A difference would implicate rate-dependent behavior but
would not localize it to one endpoint. Reject monitor-specific defaults.

Return findings with code locations, confidence, contrary evidence and
a proposed discriminating test. Do not open a PR.

## Live machine and provenance

For local review read `~/src/build-logs/pcie/HANDOFF-2026-12-20.md` and
the latest sections of `HDR-RESUME.md` there before touching hardware.
The historical procedures include superseded instructions. Review only
unless the owner asks for a hardware trial. Do not alter Apple storage,
boot policy, firmware, the live route or service isolation. Clean-room
sources only. No firmware analysis, raw MMIO, timing pulses, PCI bridge
bus-number sysfs reads, interrupt observer module, event rearm,
acknowledgment or forwarding. Coordinate all cable, bypass, power,
logout, suspend and reboot actions with the owner.

At handoff the direct Dell is still attached. The DRM route and
temporary PHY bypass are held. DP is active while PCIe
authorization remains withheld. The display automation units
are inactive and bolt has a tracked runtime mask. The camera and
route sampling jobs have finished. No sleep, reconnect or reboot
is pending. Never release a held route or lift isolation on an
attached trial. If the owner already unplugged, use the matching
local handoff and same-boot checks before any authorized cleanup.
Keep all seven Apple read-only guards intact. No PR or external
contact without owner confirmation.

The local evidence directory is `automatic/events30/direct` under the
handoff directory. Keep logs private. See `connect.log`, `follow.log`,
`extend.log`, `events25.log`, `startup-events.log`, `steady.log`,
`returncheck.log`, `late.log`, `boundary.py` and `watch1/`.
Run the offline analysis only with `python3 -I review-live.py watch1`
from there. Never repeat the one-shot attach script. The earlier
comparisons are under `automatic/rgb29/optical29` and `reverse29`.
The private direct reference is run 51, `direct-dell/attempt-1/REPORT.md`.
Do not publish raw records, identities, screenshots or proprietary PDFs.
