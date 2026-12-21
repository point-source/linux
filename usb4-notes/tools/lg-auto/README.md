# For Humans — LG 40WP95C Thunderbolt lab automation

This experiment targets the front-left USB4 port of a j614c with a direct LG
40WP95C router, a 40 Gb/s link, and the internal panel as primary.
With a verified LG profile and the direct startup options enabled,
two physical reconnects went straight to 5120×2160 at 71.998 Hz,
RGB 10 bpc, BT.2020 PQ. The display controller powered on once.
GNOME confirmed HDR 7.02 and 6.60 seconds after setup began.

Two build 26 restarts with the LG attached showed how the login
screen affects startup. With the default layout, GNOME switched from
72 Hz SDR to HDR after login and the controller cycled power. With a
temporary HDR layout for this display pair, the first modeset was
already 72 Hz HDR and the controller held that mode through login.

On build 26 with the LG alone, GNOME confirmed HDR 6 seconds
after the wake that retained the tunnel and 18 seconds after the wake
that rebuilt it. A separate suspend on build 25 with the dock attached
broke display detection and dock USB.
Keep the distribution's USB4 sleep inhibitor enabled.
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
* The system service owns the route until removal. By default it starts at 30 Hz,
  measures video traffic and permits one HPD retry after an isolated initial
  stream termination. HBR2 stays at 30 Hz. At HBR3 it checks real PQ timings
  and display identity against a temporary CTA capability description
  reconstructed from DCP attributes. Native EDID readout and arbitrary
  mastering metadata remain open work. Only the saved override is cleared.
* The user service runs GNOME's verification step before a temporary modeset.
  It preserves the built-in panel at 2× and requests the LG on its right at
  1.25×. It leaves other layouts alone. An intact wake skips clock programming.
  An owned, stalled link can get one HPD retry if DCP acknowledges link idle.
  If the router returns as a new device the service starts a fresh connection.

### First-stream recovery on the revised lab kernel

The new PLL acknowledgment wait passed on the first connection after
reboot. Linux selected HiFi bidirectional mode and disabled the competing
host packet source. Both DP adapters were enabled, the negotiated rate was
HBR3 ×4, and the host and LG TMU intervals were 0 and 16. Nevertheless the
first 30 Hz stream terminated after about a second. An automatic HPD retry
alone produced the same result. A brief disable and re-enable of time
synchronization at both ends followed by a later HPD retry recovered video.
This does not isolate the effect of the delay from the timing restart.

The lab service now checks the link identity, traffic, capability, TMU
direction and packet intervals before pulsing the two DTS bits. It opens
both adapter files before writing and restores the original values on
the same file descriptors. This uses USB4 debugfs writes, which set the
kernel's user taint flag. Treat it as an experiment specific to this
hardware. A driver implementation could serialize the operation with
the connection manager under the domain lock.

On physical reconnect one FIFO interrupt occurred two milliseconds after
HPD high, with PCLK and LCLK both zero, before the first modeset. This
blocked the original recovery. Allow exactly one such interrupt before
the first modeset, only with an otherwise isolated video termination.
Reject repeated HPD transitions, timeouts, link preparation failures
and in-stream FIFO errors. A service restart during a failed initial
connection can check that history from the time it claimed the route.

### Starting in HDR on a known LG

The 30 Hz SDR start and subsequent 72 Hz PQ modeset caused an extra
display power cycle even after the initial stream failure was fixed.
With `LG_FIRST_HDR=1`, the service can supply a previously verified
capability description before the first hotplug notification. DCP
still supplies the timings and the desktop chooses the mode.

The lab laptop enables this option in the `[Service]` section of
`lg-link.service.d/70-first-hdr.conf` alongside the direct startup
settings below. It requires `LG_START_SYNC=1`. Provision a root-owned
mode 0700 directory at `/var/lib/lg-tunnel` to remember one monitor.
The first successful HBR3 setup without a profile follows the normal
30 Hz path. After checking the live mode tables, the service caches
the serial-free CTA description with a digest of the Thunderbolt
router UUID and description in `first-hdr`. Keep this file private.

On subsequent direct connections, only the matching authorized
40WP95C can use the profile. The link must have an HBR3 allocation,
an idle display route, no downstream dock and zero video packets
before initial HPD. The service compares the active override against
the new live DCP capability data before marking the link ready.
A missing, damaged or nonmatching profile skips the early override.
An isolated stream termination can still use the guarded 30 Hz retry.
To disable this feature remove the 70-first-hdr drop-in and reload
systemd. Changes take effect on the next service start.

Two physical reconnects under the same running GNOME session each
produced exactly one HPD assertion, one modeset (timing 60, color 78)
and one power-on. Neither had a 30 Hz mode, power-off or stream
termination. The camera detected no second dark interval over the
next ten seconds after sustained desktop brightness. No frames were
stored. Both runs passed the reversing color bars and 60 one-second
HBR3 ×4 samples with no PCIe root port errors or DART fault interrupts.
The pre-mode zero-clock FIFO interrupt remained.

| Reconnect | First PQ modeset from setup | GNOME confirmation from setup | GNOME confirmation from first PHY log |
| --- | ---: | ---: | ---: |
| First | 2.92 s | 7.02 s | 10.91 s |
| Repeat | 2.92 s | 6.60 s | 10.56 s |

The profile for this test came from the already verified live LG
session. No GNOME settings were saved.

### Build 26 restart with the LG already connected

The direct LG stayed connected through a controlled route release and
restart. The service loaded the saved LG profile and exposed 72 Hz
and PQ before the only HPD assertion. All times are seconds since
kernel boot. The two modes used 5120×2160, 10-bit RGB without DSC.

| Time | Event |
| ---: | --- |
| 9.55 | USB4 video and AUX paths active |
| 10.23 | GDM greeter shell starts |
| 10.86 | Link service begins setup |
| 11.82 | HPD asserted after time synchronization restart |
| 13.81 | First modeset under GDM, timing 60, color 71, SDR |
| 16.55 | Link service confirms stable HBR3 |
| 17.18 | LG ready for GNOME |
| 18.44 | User session starts |
| 18.95 | LG session service starts |
| 20.03 | DCP selects PQ and powers the output down |
| 20.32 | Second modeset, timing 60, color 78, PQ, output powered up |
| 21.02 | GNOME confirms 71.998 Hz and BT.2100 |

DCP briefly cycled power during initialization before its first modeset.
At login the output stayed off for 283 ms in the controller log. The
camera ran after login, so the visible duration of any blank is unknown.
The timing stayed at 72 Hz through the SDR to PQ change. There was no
30 Hz fallback, stream termination or HPD retry.

The PCIe host initially reported link down. The link came up at 9.87 s
as the PCIe tunnel opened and the switch enumerated. All 29 receiver
read timeouts preceded HPD. The capability read completed at 11.85 s.
USB4 ran at two 20 Gb/s lanes in each direction. All 60 one-second
samples showed HBR3 ×4 with about 12.13 million video packets/s.
The camera detected both color bar orders and the return to the desktop.
PCIe root port error and DART fault interrupt counts stayed at zero.

### Build 26 logout and login with a temporary HDR layout

On the same boot, a temporary system monitor configuration matched only
the internal panel and the direct LG. It requested the active desktop
layout with the panel primary and the LG at 5120×2160, 71.998 Hz,
BT.2100. The login screen and desktop used the same HDR mode.
The link service stayed running throughout. The system configuration
was removed after login and the saved user configuration was unchanged.

| Seconds since boot | Event |
| ---: | --- |
| 592.99 | Previous LG session service stops |
| 593.14 | External display controller powers the output down |
| 593.23 | Controller selects 1920×1080 at 60 Hz, PQ |
| 593.46 | 1080p modeset completes, timing 53, color 78 |
| 593.54 | GDM greeter shell starts |
| 594.25 | 5120×2160 at 72 Hz, PQ, timing 60, color 78 |
| 612.99 | New user session starts |
| 613.48 | LG session service starts |
| 614.52 | GNOME confirms 72 Hz and BT.2100 on the first check |

From the stable greeter through login, the external controller logged
no further modeset, power cycle or HPD change. This differs from the
SDR to PQ switch during the earlier boot.

The brief 1080p selection during logout preceded greeter startup.
One possible cause is DRM restoring the console framebuffer when
the previous display client exits. The kernel had a 3024×1890 console
buffer. The largest advertised LG mode that fit was 1920×1080.
The trace does not identify who requested that mode.

After login all 60 one-second samples showed HBR3 ×4 at about
12.13 million video packets/s. The camera confirmed both color bar
orders and the return to the desktop. It did not record the handover.
PCIe root port error and DART fault interrupt counts stayed at zero.

### Build 26 restart with the LG attached and HDR at the login screen

One restart used the same temporary GNOME system layout as the logout
test. The layout matched the panel and direct LG, kept the panel primary
at 2× scale and placed the LG to its right at 1.25× with BT.2100.
The service exposed the verified LG capabilities before hotplug.
The first and only external modeset was 5120×2160 at 71.998 Hz,
10-bit RGB PQ without DSC. Times are seconds since kernel boot.

| Time | Event |
| ---: | --- |
| 9.53 | USB4 video and both AUX paths active |
| 10.16 | GDM greeter shell starts |
| 10.74 | Link service starts setup |
| 11.72 | Single HPD assertion |
| 13.79 | DCP finishes the PQ modeset, timing 60, color 78 |
| 16.44 | Link service confirms stable HBR3 |
| 17.08 | LG ready for GNOME |
| 72.28 | User session starts |
| 73.83 | GNOME confirms BT.2100 on the first session check |

DCP briefly cycled power during initialization before the first modeset.
There was no further external power cycle, mode change or HPD retry
through login and the post-login checks. The camera ran only after
login, so the logs cannot establish when the panel first showed video.

All 28 receiver read timeouts preceded HPD. The capability read completed
at 11.75 s. The PCIe link came up when its tunnel opened. USB4 ran at
two 20 Gb/s lanes each way. All 60 one-second samples showed HBR3 ×4,
averaging 12.13 million video packets/s. The camera confirmed both color
bar orders and the desktop return. PCIe root port errors and DART fault
interrupts stayed at zero. Removing the temporary layout left the live
mode and saved user settings intact. The service does not install a
system monitor layout.

### Restarting time synchronization before the first HPD

On two consecutive build 26 reconnects, the first 30 Hz stream ended
about 1.09 seconds after the modeset. Both recovered after restarting
time synchronization and cycling HPD. The lab option `LG_START_SYNC=1`
tests whether the same synchronization step can prevent that failure.

On a direct, idle, untrained HBR3 route the service uses the existing
300 ms interval after the display request to check for zero packets.
It checks ownership, the LG and both adapters, the empty downstream
port, the route and TMU configuration before toggling DTS at both
ends. It retains the original file descriptors for restoration.
This is the same lab debugfs operation used on a stalled first stream.
The previous single retry remains available if the stream terminates.

With the original three-second clock delay, one physical reconnect
reached 5120×2160 at 71.998 Hz in BT.2100 in 11.20 seconds from setup.
There was one HPD assertion, no stream termination and no retry.
All 60 HBR3 ×4 samples passed and the camera confirmed the reversing
bars. This is evidence for the sequence on this device. It does not
isolate the effect of the small extra delay involved in the TMU access.

### Shorter clock preparation on a direct LG link

The optional `LG_FAST_ARM=1` check requires `LG_START_SYNC=1`.
After arming the input, the service rechecks the untrained HBR3
tunnel and the idle route twice, 100 ms apart. Other configurations
retain the three-second delay. The clock operation itself still
checks that the input is armed and waits for PLL lock, release and
power acknowledgments in the driver.

On the first build 26 reconnect with both options, GNOME confirmed
72 Hz HDR in 8.40 seconds from setup. The first logged PHY event
preceded setup by 3.73 seconds. From that event to the 30 Hz modeset
took 6.63 seconds, to the 72 Hz PQ modeset 10.73 seconds and to GNOME
confirmation 12.13 seconds. These timestamps do not measure physical
insertion or the first visible frame. The first stream stayed up.
The receiver logged 13 read timeouts before HPD high, down from 52
with the original clock delay. The pre-mode zero-clock interrupt
remained. There was no further FIFO error.

A second physical reconnect under the same service process confirmed
the result. Both runs used a single HPD assertion and reached timing
60, color 78, 10-bit RGB PQ without DSC. No stream terminated. On
each run the camera saw the bars reverse and the desktop return.
All 60 one-second samples per run held HBR3 ×4 with no PCIe root port
errors or DART fault interrupts.

| Build 26 direct LG | From setup to GNOME | From first PHY log to GNOME | HPD retries |
| --- | ---: | ---: | ---: |
| Sync before HPD, original clock wait | 11.20 s | 15.09 s | 0 |
| Sync before HPD, shorter wait | 8.40 s | 12.13 s | 0 |
| Same process, shorter wait repeated | 8.06 s | 11.72 s | 0 |

These settings are local opt-ins. On the lab laptop the `[Service]`
section of `lg-link.service.d/65-direct-lg.conf` contains
`Environment=LG_START_SYNC=1` and `Environment=LG_FAST_ARM=1`.
Removing this drop-in and reloading systemd reverts to the earlier
retry on the next service start. The earlier retry remains available
as a fallback on a terminated first stream. The public service
defaults to the original sequence.

### Optional earlier retry during initial setup

On builds 25 and 26 the first stream terminated about 3.1 seconds
after HPD high. The service then waited another 13 seconds before
restarting time synchronization. With all three options off, the service uses
the full observation window.

The first opt-in trial required zero counted packets. It did not
take the early retry on physical reconnect. The ordinary retry restored
HDR in 33.0 seconds from link setup. That version did not log which
condition blocked the early retry. A separate stalled first stream
on build 25 had counted 29,891 packets in 300 ms.

Setting `LG_EARLY_RETRY=1` in the link service now adds one checkpoint
after ten polls on the first HPD only. On an otherwise eligible direct
HBR3 link it checks the journal for an isolated termination and logs
the traffic counts. Three consecutive 300 ms samples must each stay
below the existing 60,000 packet stall threshold. The service rechecks
the link and downstream dock state. The usual retry checks run again,
including a fresh journal read before resynchronization. There is still
only one retry. The checkpoint does not run on the retained route wake
or on the HPD cycle that retrains an existing route.

Offline tests cover slow starts, residual packets, returning traffic,
a dock appearing, a changed event history and a missing journal.

On build 26 the same service process handled two consecutive physical
reconnects with the revised checkpoint. Times start when the link service
begins setup and end when GNOME confirms 5120×2160 at 71.998 Hz in
BT.2100. Router discovery precedes that interval.

| Reconnect | Packets per 300 ms | Sync restart | HDR confirmed |
| --- | --- | ---: | ---: |
| Original zero-packet check | No early retry | 20.82 s | 32.98 s |
| Revised check, first run | 29,905 / 29,897 / 29,908 | 10.81 s | 22.62 s |
| Revised check, repeat | 29,902 / 29,904 / 29,898 | 10.78 s | 23.46 s |

Both revised runs still needed one HPD cycle after the first stream
terminated. Receiver read timeouts (53 and 51) ended before the first
HPD assertion. Each run had a single zero-clock FIFO interrupt just
after that assertion, before the first modeset. DCP reached 10-bit RGB
PQ without DSC. Each run passed 60 one-second HBR3 ×4 samples and a
camera check of the reversing bars. PCIe root port errors and DART
fault interrupts stayed at zero.

The option remains off by default. On the lab laptop a local systemd
drop-in sets `Environment=LG_EARLY_RETRY=1` under `[Service]` for
`lg-link.service`. Removing the drop-in and reloading systemd restores
the full wait on the next service start. Keep the service running while
the display is in use. These tests cover physical reconnects after login.

### Physical reconnect on build 25

The first replug exposed the zero-clock interrupt and required a service
update and restart. The next unplug and replug ran under the same service
process from removal through HDR selection. The service released the route
in 3.3 seconds. It detected the failed first stream, restarted time
synchronization and toggled HPD once. From starting link setup to GNOME
confirming BT.2100 took 32.2 seconds. DCP selected timing 60, color 78,
10-bit full-range RGB with EOTF 2 and no DSC. DRM reported XR30 and an
849250 kHz pixel clock. A camera detected a reversal of the color bars
and return to the desktop. No manual setup or service restart occurred
during this reconnect. All 60 one-second samples stayed at HBR3 ×4,
averaging 12.13 million video packets per second. No further FIFO
interrupt or teardown appeared during the measurement.

### Suspend-to-idle on build 25

One coordinated test with no external storage reached suspend-to-idle
and woke the laptop. Both routers remained present. DCP logged an ignored
hotplug callback during a modeset. DRM reported disconnected and disabled
even as HBR3 video continued at about 12 million packets per second.
The original service declined to cycle a busy tunnel. With that service
stopped, one display-only HPD cycle restored 72 Hz PQ. Restarting the
service then preserved the active layout.

The updated service can try that recovery once on a fresh wake marker.
After waiting for normal recovery it requires the same owned LG session,
saved EDID override, 72 Hz limit, disconnected and disabled DRM output,
exact HBR3 negotiation and continued video traffic. HPD low must drain
traffic and produce a fresh DCP zero link-rate acknowledgment before
rearm. There is no clock or time synchronization restart in this path.
The second LG-only test below exercised this case on hardware.

Both downstream dock USB controllers became inaccessible during resume.
The PCI driver reported error -19 on both, even though the system counted
a successful sleep. The dock's PCI Ethernet interface resumed. Display
recovery alone left USB offline. Avoid suspend with the dock connected,
especially with external storage.

### Build 25 with only the LG attached after login

After a cold start with the cable out, the LG negotiated two lanes at
20 Gb/s in each direction. The original 30 Hz stream terminated without
the dock too. The same automatic retry restored HDR 32.5 seconds after
setup began. Neither service restarted. All 60 one-second samples held
HBR3 ×4 and averaged 12.13 million video packets per second. A camera
saw the test bars swap sides and the desktop return. Linux reported
PCIe I/O window assignment warnings but no DART fault interrupt.

The first LG-only suspend completed with zero device resume failures.
The display still failed to return. DCP reported a link preparation
failure, then DP OUT disappeared 0.88 seconds after resume and returned
2.76 seconds later. The router stayed present throughout. The service
stopped its attempt on the transient adapter loss. The connection
manager rebuilt the paths but the receiver had yet to finish training.
DRM was disconnected, the common capability was `0x0d402334`, and video
traffic was zero. With the service stopped, one guarded HPD cycle
restored 72 Hz PQ without reprogramming the PLL or changing timing sync.

On a fresh wake with a previously ready session, the updated service
waits four seconds before classifying the tunnel and tolerates transient
adapter errors for up to eight checks. For the rebuilt tunnel above,
it requires an unchanged LG, the saved override, the owned route,
idle DRM, no downstream dock and zero video for one second. The existing
drain and fresh zero link-rate acknowledgment checks still apply.
A healthy stream skips the HPD cycle.

#### Automatic recovery on the second LG-only wake

With the updated service, GNOME confirmed 5120×2160 at 71.998 Hz in
BT.2100 17.0 seconds after the kernel reported suspend exit. The same
service processes ran throughout. DCP ignored a connected callback
during modesetting. DRM lost the display while the negotiated HBR3
stream kept carrying video. The service detected this condition and
cycled HPD once. DCP restored 10-bit RGB PQ at timing 60 and color 78.

All 60 one-second samples held HBR3 ×4 and averaged 12.13 million video
packets per second. A camera confirmed the color bars reversed and the
desktop returned. Device resume failures, DART fault interrupts and
PCIe root port error counts remained at zero.

DP OUT stayed present during this test. The next test exercised the
other recovery path.

#### Automatic recovery after the DP tunnel was rebuilt

The third LG-only suspend lasted about four minutes. DCP reported a
link preparation failure, then the monitor's DP OUT adapter went away
for 2.76 seconds. The LG router stayed connected. USB4 rebuilt the video
and AUX paths, but the receiver had yet to finish training. The kernel
logged 87 receiver read timeouts over 6.54 seconds. They stopped before
the service raised HPD again.

The service recognized the idle, untrained tunnel and cycled HPD once.
GNOME confirmed 5120×2160 at 71.998 Hz in BT.2100 18.0 seconds after
suspend exit. DCP selected timing 60 and color 78 with 10-bit RGB PQ
and no DSC. Neither service restarted. All 60 one-second samples held
HBR3 ×4 and averaged 12.13 million video packets per second. The camera
confirmed the test bars reversed and the desktop returned. No device
resume failures, DART fault interrupts or PCIe root port errors were
recorded.

Both automatic recoveries used the same software. The tests exercised
two distinct wake conditions once each. They do not establish a sleep
duration threshold. Each suspend used a one-time bypass of the USB4
sleep blocker, which remained enabled afterward.

### Experimental kernel wake handling in build 26

On the j614c, the lab route uses the same DCP as the physical HDMI
socket. The two LG-only wake logs both showed the socket reporting
disconnected. On the wake with live video, the display controller
also sent a positive hotplug callback during the modeset, which the
driver discarded.

The new experiment requires `appledrm.lg_tunnel_wake=1` at boot.
The option defaults off. It applies to the external DCP on this board
after the lab route request and HPD assertion succeed with PHY bypass
enabled and the HDMI socket empty. Keep the physical HDMI cable out.
While the lab route is active, the fixed socket no longer controls
link teardown. Suspend still invalidates the DRM connection because
a cable can be removed during sleep.

A positive callback during the resume modeset is held until that
modeset succeeds. A negative callback, HPD low or a failed modeset
cancels the deferred connection. The existing service remains available
when the DP adapter disappears and the tunnel needs retraining.

#### LG-only hardware test with the DP tunnel retained

With the option enabled, the front-left LG reached 5120×2160 at
71.998 Hz in BT.2100 automatically. Initial attachment still needed
one time synchronization restart and one HPD cycle. The PCIe bridge
I/O window allocation warnings appeared again on attachment.

After one s2idle cycle, the kernel logged
`LG tunnel connected during resume modeset` 260 ms after suspend exit.
The connector had a valid mode. The service did not cycle HPD and
there were no DP receiver read timeouts. GNOME confirmed the layout
at 6.0 seconds, down from 17.0 seconds on the comparable build 25 wake.
That interval includes the service's four-second wait for possible
adapter changes. The time to the first visible frame was not measured.

DCP resumed 10-bit RGB PQ without DSC. The USB4 link ran at two
20 Gb/s lanes in each direction. Before and after suspend, HBR3 ×4
held for 60 one-second samples and the camera confirmed the color
bars reversed and the desktop returned. Both services stayed up.
Device resume failures, DART fault interrupts and PCIe root port
error counts stayed at zero. The USB4 sleep blocker remained enabled
after the one-time bypass.

#### LG-only hardware test with the DP tunnel rebuilt

After roughly four minutes in s2idle, DCP failed to prepare the link
and reported a negative hotplug during the modeset. The kernel did
not publish a successful connection. The LG router stayed present
but its DP OUT adapter disappeared for 2.71 seconds. USB4 restored
the video and AUX paths. The kernel logged 88 receiver read timeouts
over 6.62 seconds, ending just before the service raised HPD again.

One automatic HPD cycle restored 5120×2160 at 71.998 Hz. DCP selected
timing 60 and color 78 with 10-bit RGB PQ and no DSC. All 60 samples
held HBR3 ×4 and averaged 12.13 million video packets per second.
Camera checks confirmed changing video and the desktop returned.
Neither service restarted. No device resume failure, DART fault
interrupt or PCIe root port error was recorded.

| LG-only wake | Build 25 | Build 26 | HPD cycles (25 → 26) |
| --- | ---: | ---: | ---: |
| DP tunnel retained | 17.0 s | 6.0 s | 1 → 0 |
| DP tunnel rebuilt | 18.0 s | 18.0 s | 1 → 1 |

Times run from suspend exit to GNOME confirmation. Each cell represents
one test. The results do not establish a sleep duration threshold.
Both build 26 trials used separate one-time sleep blocker bypasses.
The dock and physical HDMI socket were empty throughout.

### Reconnecting the downstream OWC dock

Disconnecting just the dock after the failed resume left the LG streaming.
On reconnection the dock returned at two lanes of 20 Gb/s and the PCIe
tunnel activated in both directions. The LG's downstream PCIe bridge
remained runtime suspended in D3hot for more than 30 seconds. Selecting
`on` for this empty port brought back both USB controllers, their devices
and gigabit Ethernet. The port stayed active after restoring `auto`.

Meanwhile DRM and GNOME still reported an enabled display. The video
counter was frozen and a camera saw no color bars. Restarting the link
service triggered one HPD retry on the retained route. GNOME confirmed
72 Hz PQ within 20 seconds. All 60 subsequent samples averaged 12.13
million packets per second and the camera saw the bars reverse again.

The service now watches for a new authorized OWC router behind the
same ready LG. It waits four seconds for normal enumeration. Only the
matched, empty, suspended bridge can receive a temporary runtime power
request. It restores automatic power management through the original
file descriptor. No PCI rescan, unbind or reset is requested. Three
consecutive one-second samples with zero video packets on the same
enabled HBR3 display allow one display-only retry. A changed session,
foreign override or continuing video prevents that retry.

A second physical test took a different path. The video stream stayed
live and the service left HPD alone. Linux missed PCIe removal and kept
stale devices under the bridge. During unplug the kernel disabled the
Apple DART fault interrupt after repeated unhandled interrupts. The dock
router reappeared, but its PCI endpoints were still inaccessible and
Ethernet had no carrier. The service skipped the occupied bridge.

With the service stopped, no external storage, both dock interfaces down
and Wi-Fi connected, a manual Linux hotplug cycle of just the stale dock
slot restored USB and gigabit Ethernet. HBR3 video continued. The DART
interrupt remains an open issue. Avoid further dock cycles and storage
testing on the affected boot. The service does not automate slot removal.
The empty-bridge and stalled-video branches have offline coverage and
still need a matching hardware recurrence for end-to-end verification.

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
  LG's bidirectional mode. The next boot confirmed that ordering.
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
unchanged. The physical reconnect results above cover a separate test.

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

### Experimental recovery of a rebuilt LG tunnel

The overnight build 27 log showed a rebuilt video path 3.65 seconds
after resume. The service waited for adapter changes for four seconds
and polled for another four before checking for zero traffic. Its
normal HPD retry cleared the override and capped refresh at 30 Hz.
The display then switched from SDR to 72 Hz HDR.

The opt-in service setting `LG_FAST_WAKE=1` requires `LG_FIRST_HDR=1`
and an existing validated HDR profile. It keeps the initial four-second
delay. An idle, untrained direct HBR3 tunnel with a matching profile
can skip the remaining polls. The service still checks for one second
of zero video before lowering HPD. If a healthy stream returns during
that sample, the service leaves it running. After the drain and zero
link-rate acknowledgment, the service rearms the input and verifies
the profile and route again before raising HPD with 72 Hz available.
The compositor selects the actual mode.

Offline tests cover the accelerated path and rejection cases. Hardware
timing and the first mode on wake remain to be tested. Leave the option
unset to retain the previous behavior. This is a lab service experiment
separate from the kernel bandwidth change.
