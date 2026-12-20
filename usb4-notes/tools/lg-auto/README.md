# For Humans — LG 40WP95C Thunderbolt lab automation

This experiment targets the front-left USB4 port of a j614c with a direct LG
40WP95C router, a 40 Gb/s link, and the internal panel as primary. The manual
baseline was 5120×2160 at 71.998 Hz, RGB 10 bpc, BT.2020 PQ with the LG
reporting HDR. The automated sequence is awaiting its first hardware boot.
The driver uses observed register values and a fixed port mapping. Keep
other external display routes disconnected during testing.

The separate WIP integration branch carries the same opt-in transport
changes in the maintainer's CIO4 driver. This service also requires the lab
DCP and crossbar controls, counters, Linux debugfs, and GNOME. The WIP branch
alone lacks those pieces. Neither public branch is a boot image for this
machine.

## How it works

* With built-in USB4, Apple NHI and PHY drivers, the lab option
  `thunderbolt.apple_lg=1` requests bidirectional HiFi timing on the matched
  link by skipping CL state enablement. The NHI's root-only `lg_prepare`
  attribute checks both video adapters, the route, rate, link width and
  active domains. NHI removal waits for the attribute operation. The PHY
  driver takes its own lock and checks USB4 power and mode before register
  access. The three commands arm the input, start its clock, or acknowledge
  pending events after HPD low. No userspace physical memory access is used.
* The service expects the existing lab entry with
  `thunderbolt.apple_dp_quirks=24576` for counters,
  `thunderbolt.apple_hbr3_budget=1`, `thunderbolt.bw_alloc_mode=0`,
  `thunderbolt.dprx_timeout=-1`, `appledrm.hdr10_test=1`, and
  `appledrm.max_refresh=30`. Leave DP rate reduction enabled. The budget
  option affects accounting and cannot guarantee concurrent dock bandwidth.
* The system service owns the route until removal. It starts at 30 Hz,
  measures video traffic and permits one HPD retry after an isolated initial
  stream termination. HBR2 stays at 30 Hz. At HBR3 it checks real PQ timings
  and display identity before supplying a temporary CTA capability description
  reconstructed from DCP attributes. Native EDID readout and arbitrary
  mastering metadata remain open work. Only the saved override is cleared.
* The user service runs GNOME's verification step before a temporary modeset.
  It preserves the built-in panel at 2× and requests the LG on its right at
  1.25×. It leaves other layouts alone. An intact wake skips clock programming.
  An owned, stalled link can get one HPD retry if DCP acknowledges link idle.
  If the router returns as a new device the service starts a fresh connection.

## Validation and rollback

Run `/usr/bin/python3 -I test-lg.py` for offline tests. On the prepared lab
system, review the files before running `bash install.sh` as the session user.
It enables the units for the next opted-in boot. The root service executes
only installed code from the root-owned libexec directory. Inspect
`journalctl -b -u lg-link -u lg-wake` and
`journalctl --user -b -u lg-session`. With active HDR, run
`sudo /usr/bin/python3 -I /usr/local/libexec/lg-tunnel/lg-link.py check`
and `/usr/bin/python3 -I /usr/local/libexec/lg-tunnel/lg-session.py check`.
Check the monitor OSD separately. Test cold attach, hotplug, and wake as
separate cases. Do not run manual probes alongside the link service.

After disconnect and confirmed route release, disable the units with
`systemctl --user disable --now lg-session` and
`sudo systemctl disable --now lg-link lg-wake`. Remove the two new lab
arguments `thunderbolt.apple_lg=1` and `thunderbolt.apple_dp_quirks=24576`
from the test entry for the next boot. The previous lab kernel, modules,
initramfs and boot entry were also backed up before installation.
