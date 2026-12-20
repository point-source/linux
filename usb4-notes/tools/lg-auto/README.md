# For Humans — LG 40WP95C Thunderbolt lab automation

This experiment targets the front-left USB4 port of a j614c with a direct LG
40WP95C router, a 40 Gb/s link, and the internal panel as primary. The manual
baseline was 5120×2160 at 71.998 Hz, RGB 10 bpc, BT.2020 PQ with the LG
reporting HDR. On the first automation boot, the clock and host timing needed manual
intervention. Once recovered, the service completed a display-only reconnect
at 72 Hz HDR. The revised cold start and real suspend remain to be tested.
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

## Display-only reconnect

For a controlled modeset test on an already streaming, service-owned LG, run

```sh
sudo /usr/bin/python3 -I /usr/local/libexec/lg-tunnel/lg-link.py reattach
```

This briefly blanks the LG. It queues one request for the current connection
and expires it after five seconds. Follow progress with
`journalctl -b -fu lg-link`. The service drops HPD, waits for DRM idle, low
packet count and a fresh zero link-rate acknowledgment, clears its own EDID,
acknowledges input events, then asserts HPD. It restores the temporary HDR
capabilities only after video returns. The Thunderbolt fabric and PLL stay up.
This does not enumerate an absent router or recover a dead Type-C port.
The USB4 port's offline rescan only searches for retimers. Resetting the
controller would also affect downstream network and storage devices.

## Hardware findings

* The j614c first stopped with an I/O error just after the PLL release write.
  The release register had settled to the expected value and the lock bit
  was set. The next clock output step had yet to run. The follow-up driver
  polls release with a 100 ms bound.
* The first bidirectional HiFi link had a router packet interval of 16
  while the host retained 1000. Negotiation completed but video repeatedly
  stopped at about 100,000 packets per second. After setting the host
  interval to zero with synchronization paused, an HPD cycle restored
  video. The follow-up driver disables the host source when selecting the
  LG's bidirectional mode. Test the resulting initialization order on boot.
* A separate software cycle on the recovered link returned to 72 Hz PQ in
  roughly 12 seconds. Both router instances and network device identities
  persisted. Sixty one-second samples averaged 12.04 million video packets
  per second. A camera observing the panel detected a reversal of the color
  bars and return to the desktop. The resume handler also left healthy
  scanout intact on a simulated wake event.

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

## Repeatability and concurrent storage traffic

With a healthy service-owned HDR display and the desktop unlocked, run
`/usr/bin/python3 -I lg-repeat.py run` as the session user with noninteractive
sudo configured. This intentionally blanks the external display six times.
It requires an unchanged Thunderbolt and network device topology and AC
power. Each cycle waits for a new ready generation, confirms the GNOME
layout, samples HBR3 counters, and checks the kernel log for exactly one
HPD transition in each direction and the final DCP PQ mode. Hold times
increase from 15 seconds to 60 seconds. A failed check ends the series.

For the concurrent storage test the SuperSpeed port on the downstream
Thunderbolt 3 dock negotiated 5 Gb/s with a UAS device. We issued aligned
1 MiB sequential direct reads from separate regions of its data partition,
discarding bytes in memory. Block device sector counters confirmed zero
writes. This measures host-bound data and simultaneous display stability.
The separate outbound test below uses a synchronized file write.

| Read queue depth | Duration | Data rate |
| --- | --- | --- |
| 1 | 15 seconds | 326.37 MB/s |
| 4 | 30 seconds | 364.39 MB/s |
| 4 | 30 seconds | 365.80 MB/s |

The LG was running 5120×2160 at 71.998 Hz in 10-bit RGB PQ. Its ingress
video counter averaged 12.14 million packets per second across 75 samples.
During the final read, a camera detected the color bars switching sides and
the desktop returning. No USB reset, display FIFO error, or I/O error was
reported during those reads.

All six display-only reconnects passed on the recovered link. From command
start to a new ready generation and GNOME HDR confirmation took 11.88 to
11.89 seconds with half-second polling. Each transition produced exactly
one HPD low/high pair. The USB4 router and network device identities stayed
unchanged. Fresh physical attachment and suspend are separate test cases.

### Outbound USB storage traffic during HDR scanout

A 4 GiB file write through the dock's 5 Gb/s UAS connection took 20.139
seconds, or 213.27 MB/s (1.71 Gb/s). The test repeated a 16 MiB random
buffer, called fdatasync every 256 MiB and included the final fsync in
the timing. The partition reported 8,389,512 sectors written, including
filesystem overhead. The immediate byte comparison passed but was served
primarily from cache. The temporary file was removed.

Across 22 samples covering the transfer and verification the link remained
at HBR3 ×4 with an average of 12.10 million video packets per second.
GNOME reported the 72 Hz HDR layout before and after the test. The
kernel logged no display FIFO error, USB reset or I/O error during the run.
This establishes simultaneous operation at the measured rate. The storage
device, filesystem and sync policy all affect throughput, so this test
does not establish the maximum remaining USB4 bandwidth.
