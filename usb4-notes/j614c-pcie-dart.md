# For Humans — j614c front-left PCIe DART trial

The LG remained connected directly to the front-left USB4 port during
a restart of lab build 26. The downstream dock and physical HDMI port
were empty. The only change to the active device tree was an increase
in the PCIe DART register range from 16 KiB to 128 KiB.

## Boot and display baseline

* The live device tree and Linux resource map both showed the 128 KiB
  region at 0x38c000000. It ends immediately before the first PCIe port
  resource. The DART initialized with 256 streams. The original Linux
  boot bundle was restored on disk and compared byte for byte with
  the backup while the running kernel retained the trial range.
* The PCIe host initially reported no link. Both tunnel paths activated
  and the link came up at 10.35 seconds. The root port and six switch
  ports enumerated. The LG downstream bridge was empty in D3hot with
  automatic runtime power management.
* USB4 ran two 20 Gb/s lanes in each direction. All 28 receiver read
  timeouts preceded the single HPD assertion. The first external modeset
  at 14.29 seconds was 5120×2160, 71.998 Hz, 10-bit RGB PQ without DSC.
  No further modeset or external power cycle occurred through login.
* All 60 one-second samples showed HBR3 ×4, averaging 12.13 million
  video packets per second. The camera confirmed both color bar orders
  and the desktop return after login. PCIe root error counters, DART
  fault interrupts and unhandled interrupt counts stayed at zero.

The wider range includes the stream exception bitmap at offset 0x4000.
The driver also checks the hardware revision before using that path.
The mapping and zero interrupt count alone cannot prove that the path
was selected or that it handles a dock removal correctly.

## Dock attached after login

The storage-free Thunderbolt 3 dock appeared downstream of the LG and
was authorized at two 20 Gb/s lanes in each direction. About four seconds
later the LG downstream port woke, reported link up and discovered the
dock's upstream switch. Linux then reported “No bus number available for
hot-added bridge”. The dock had no secondary bus, USB host or Ethernet
interface. The switch and downstream port returned to D3hot.

The root port covered buses 01–7f. The display's switch covered 02–07
and each of its five downstream ports had a single bus. The dock arrived
on 04–04. No additional bus was available behind that port even though
the root had ample space. The display held HBR3 ×4 for another 60 samples
and the camera confirmed both bar orders and the return to the desktop.
PCIe root errors and DART interrupt counts remained zero.

## Bus allocation experiment

An arm64 QEMU fixture used a root port spanning 01–7f, a switch with
two fixed and three hotplug ports, and a second switch with an xHCI
endpoint. The fixture deferred discovery of the second switch until
after the first scan, then invoked the PCI hotplug bridge helper. This
tests bus allocation without emulating Apple hardware or USB4 signaling.

* The plain child scan reproduced the 04–04 range and failed hot-add.
* Using the hotplug helper for the initial scan alone was insufficient.
  A subsequent plain scan with bus reassignment lost the reservation.
* Passing the available bus count on both scan paths preserved 04–2c.
  The delayed switch and xHCI endpoint enumerated and the endpoint BAR
  was assigned, with and without an intervening scan.

The separate PCI candidate is e945b5eff4de064cb1eb8f9188f76d1719ec36dc.
It has not run on the laptop. Resource sizing for a populated dock and
interrupt handling on removal still require hardware tests.

## Dock removal with only the switch present

USB4 acknowledged removal and deactivated the dock's PCIe paths. The
display reported its downstream port empty. After 90 seconds Linux
still listed the dock switch in D3hot behind the suspended LG port.
No PCIe hotplug removal event appeared. DART interrupt and unhandled
counts and all root error counters remained zero. The LG passed another
60 HBR3 ×4 samples with its HDR layout intact.

This run left a stale PCI device even without an interrupt storm.
The dock controllers had never enumerated, so the earlier removal
failure with active controllers remains untested. No slot reset or
manual PCI rescan was performed.

## Memory window experiment

The empty LG port had a 2 MiB non-prefetchable memory window. A prior
successful enumeration of the same dock used 6 MiB. The host bridge
has 1023 MiB of non-prefetchable space.

A second arm64 fixture assigned the initial hierarchy's resources
before revealing a dock with four populated downstream ports and a
fifth hotplug port. It used four xHCI endpoints to exercise allocation.
With the bus candidate and a 2 MiB window the switch enumerated but
the endpoint BARs could not be assigned. With 8 MiB all four received
addresses. The original scan also assigned all four with the diagnostic
kernel option `pci=hpbussize=8,hpmmiosize=8M`. These settings affect all PCI
hotplug bridges. The next trial tested them on the laptop.

## Hardware trial with temporary PCI reservations

Lab build 26 booted with the same 128 KiB DART range and the diagnostic
option `pci=hpbussize=8,hpmmiosize=8M`. Only the LG was connected to
the front-left port. The original Linux boot bundle and entry were
restored automatically 10 seconds into boot. Both matched their backups.

| LG downstream port | Previously | This boot |
| --- | --- | --- |
| Bus range (hex) | 04–04 | 04–0b |
| Non-prefetchable memory | 2 MiB | 8 MiB |
| Prefetchable memory | 2 MiB | 2 MiB |

Linux assigned all three hotplug ports eight bus numbers each. The
empty dock port was suspended in D3hot. The existing legacy I/O port
allocation warnings recurred. Both memory windows were assigned.

USB4 negotiated two 20 Gb/s lanes each way. All 28 DPRX read timeouts
preceded HPD. The first and only external modeset was 5120×2160 at
71.998 Hz, RGB10 PQ without DSC. HBR3 stabilized at 16.48 seconds.
The desktop confirmed the same HDR layout after login. The camera
confirmed the two color patterns and return to the desktop.
All 60 one-second samples showed HBR3 ×4, averaging 12.13 million
video packets per second. DART interrupt and root error counts stayed
at zero. The standalone PCI scan patch was absent from this build.

## Populated dock on the reservation trial

The LG and downstream Thunderbolt 3 dock each negotiated two 20 Gb/s
lanes per direction. Initial PCIe enumeration succeeded. The dock switch
received 05–0b. Its four populated ports received 1 MiB each and the
empty hotplug port received the remaining 4 MiB. Both Fresco Logic xHCI
controllers bound, four USB buses appeared, and the Intel Ethernet link
reached 1 Gb/s full duplex. The USB Ethernet adapter registered without
carrier. FireWire enumerated without a driver. Legacy port I/O assignment
warnings included the Intel NIC, but its memory BARs were assigned.

The observer read the PCI secondary and subordinate bus attributes.
On this kernel those reads take a runtime power reference and read
configuration space. The first snapshot began about 70 ms before PCIe
reported card presence. The scan confirms resource allocation, but the
wake source is uncertain. Subsequent monitoring omits these attributes.

### Downstream link loss

The first two USB4 unplug events arrived roughly 14 and 20 seconds
after activation without a manual cable change. A third occurred around
107 seconds and a fourth around 201 seconds. The fourth occurred after
the observer stopped reading bus numbers. Each time the downstream
PCIe tunnel came back. Linux
kept its existing PCI children. The LG port logged card presence and
link up only at the initial attachment. Its hotplug MSI count was one.
The dock switch's secondary and subordinate numbers read back as zero
after the first two events. Its downstream bridges returned all ones.
Intel Ethernet timed out, and one xHCI controller stopped responding.

At the first loss the DART logged stream exception bit zero. One
interrupt was handled with zero unhandled interrupts. This confirms
execution of the bitmap handler on this boot. No interrupt storm or
PCIe root error was observed. The log does not identify what caused
the downstream link loss.

All 60 video samples spanning the first two losses remained at HBR3 ×4.
The camera confirmed the color patterns and desktop return after those
losses. No external modeset or HPD retry occurred during that interval.

## Single software recovery with the dock still connected

Wi-Fi was connected, the dock had no storage, and its network link
was down. After pausing the display service, reads of the two xHCI
controllers and Intel NIC returned all ones for vendor and device IDs.
A single disable and enable of the LG downstream PCIe slot released
the stale children and enumerated the dock again. This slot does not
advertise physical power control. The Thunderbolt router stayed present.

* The stale empty dock port could not transition from D3cold to D0
  during removal. The DART reported one more stream 0 exception during
  re-enumeration. The cumulative count was two, with none unhandled.
* Both xHCI drivers bound, four USB buses returned, and the USB Ethernet
  adapter registered again. Intel Ethernet negotiated 1 Gb/s full duplex
  about 3 seconds after slot enable. RX and TX packet counts increased
  with no recorded packet errors.
* The display service resumed the owned route. The camera confirmed the
  pattern reversal and desktop return. All 60 subsequent one-second
  samples showed HBR3 ×4 at an average 12.13 million video packets/s.

The USB and PCI device lists matched five minutes later, with the
Intel link still up and no further downstream router loss observed.

### Pending hotplug events

Around 90 seconds after recovery a read-only check of the active LG
downstream port with the display service paused showed PCIe Slot
Control 0x1028 and Slot Status 0x0148. Presence and link state changes
were both pending, with both event enables, hotplug interrupts and MSI
enabled. The port's hotplug interrupt count remained one. The status
bits were left untouched.

Linux's PCIe hotplug handler normally acknowledges those changes by
writing back the event bits. A pending bit can prevent another MSI
until it is cleared. The snapshot cannot date the events or explain
why the initial notification was missed.

### Physical removal after recovery

The dock stayed online for over nine minutes before deliberate removal.
USB4 removed its router. The hotplug interrupt count stayed at one
and the DART count stayed at two. More than 110 seconds later Linux
still listed both USB controllers and reported carrier on the physically
disconnected Intel NIC. No PCIe root errors were recorded.

The LG retained its dual-lane USB4 link, but the live HBR3 stream check
failed after removal. Restarting the existing display service issued
one HPD retry. DCP selected timing 62 and color 71 before returning to
timing 60 and color 78. The HBR3 and GNOME HDR checks then passed.
Automatic recovery on dock removal remains unresolved.

## One-boot hotplug polling trial

Lab build 26 retained the temporary 128 KiB DART range and PCIe
reservations. This run enabled native PCIe hotplug polling with a
one-second interval for all hotplug ports. The original Linux boot
entry and bundle were restored automatically about ten seconds into
boot. Both files matched the backups.

Three polling threads were running with the LG alone. The hotplug
driver had no interrupt entries. The kernel log showed bus ranges
04–0b, 0c–13 and 14–1b. Each port had an 8 MiB non-prefetchable
window and a 2 MiB prefetchable window. The empty dock port remained
suspended in D3hot. Legacy I/O port allocation warnings persisted.
All memory windows were assigned.

The LG negotiated two 20 Gb/s lanes per direction. All 28 DPRX read
timeouts preceded the single HPD assertion. The only external modeset
was 5120×2160 at 71.998 Hz, 10-bit RGB PQ without DSC. The link service
reported stable HBR3 at 16.50 seconds. GNOME confirmed the HDR layout
after login. The camera confirmed both color patterns and the return
to the desktop.

All three polling threads continued to run during a 60-second passive
check. Negotiated USB4 rates, lane counts and the display service's
ready token stayed unchanged. DART and PCIe root error counters stayed
at zero. Observations used kernel logs and cached PCI resources, without
reading bridge bus numbers from sysfs or polling DP registers manually.

### First downstream attachment with polling

The OWC dock was connected to the LG with no storage attached. PCIe
hotplug reported card presence and link up 454 ms after the tunnel's
upstream path activated. The previously empty port resumed to D0.
Enumeration preceded the display service's four-second fallback and
the service logged no bridge wake or HPD retry.

The switch received buses 05–0b inside the LG's 04–0b reservation.
Both xHCI controllers bound and registered four USB buses. Intel
Ethernet negotiated 1 Gb/s full duplex 3.40 seconds after path
activation. The USB Ethernet adapter registered without carrier.
FireWire remained unbound. Legacy I/O allocation warnings continued,
including the Intel adapter's I/O BAR. Memory BARs were assigned.

All 300 one-second samples showed two 20 Gb/s lanes in each direction
on both links and Intel carrier with zero RX and TX errors. Packet
counts advanced in both directions. All four polling threads ran.
The DART interrupt and PCIe root error counters stayed at zero. The
camera confirmed both color patterns and GNOME retained 72 Hz HDR.
There was no spontaneous disconnect in this interval. This single
attachment does not establish the cause of the earlier link losses.

### Removal with polling

During the requested disconnection, USB4 reported two departures
3.80 seconds apart with a short reappearance in between. The logs
do not identify the cause of the extra transition.

* The LG port reported link down 416 ms after the first departure.
  The departing dock's own hotplug port logged three missing responses.
  All four USB buses were deregistered within 0.78 seconds.
* The PCIe tunnel came back 1.14 seconds after the first departure.
  The LG port reported link up 692 ms later and both USB controllers
  registered again.
* The LG port reported the second link down after 264 ms. A USB
  Ethernet register read timed out during teardown, followed by
  device-gone errors. The last USB bus was deregistered 5.93 seconds
  after that departure.

The PCIe device count returned from 17 to seven. Both dock network
interfaces and all downstream USB devices disappeared. Three hotplug
polling threads remained. The empty LG port returned to D3hot and
Wi-Fi carried the default route. DART and PCIe root counters stayed
at zero. The display service did not restart or cycle HPD. The camera
confirmed both pattern orders and the desktop after removal, with
GNOME still reporting the 72 Hz HDR layout.

### Deliberate reconnection with polling

On the next connection, the LG port reported link up 512 ms after
PCIe path activation. Both xHCI controllers registered their USB
buses within 0.75 seconds and Intel Ethernet negotiated 1 Gb/s full
duplex after 3.42 seconds. The cached PCI and USB topology, memory
assignments and driver bindings matched the first attachment.
Legacy I/O warnings persisted.

Over 120 seconds, an active xHCI controller delivered 937 MSI-X
interrupts and Intel Ethernet delivered 1,626. The four hotplug
threads each ran 117 times and used about 2.16 ms of CPU time in
total. These thread counters exclude indirect work and say little
about power draw. Endpoint MSI-X activity does not establish that
the LG port can deliver hotplug MSI.

All 300 one-second samples retained both bonded links, Intel carrier
and the display ready token. Ethernet packet counts advanced in both
directions without RX or TX errors. Neither the DART interrupt count
nor the PCIe root error counts increased. No service restart, bridge
wake fallback or display retry occurred. GNOME confirmed the 72 Hz HDR
layout and the camera saw both color patterns and the desktop.

Polling handled removal and re-enumeration on this boot. It applies
to all hotplug ports and remains a diagnostic workaround. The missed
interrupt on the previous boot is still unexplained.

### Second deliberate removal with polling

The LG reported one downstream router departure after 8 minutes
52 seconds of continuous attachment. The dock's own hotplug port
logged two missing responses. The LG port reported link down after
802 ms. Linux deregistered the last of four USB buses after 1.15
seconds. The earlier USB Ethernet timeout did not recur.

The downstream link briefly reported up again during teardown.
A scan began 980 ms after departure, followed by another unplug
event about 83 ms later. The router ROM read failed with ENOTCONN.
No second router registered and no new PCIe path activated. The
cause of these short link transitions remains open.

The cached PCI and USB topology matched the LG-only baseline. Both
dock interfaces were gone and the empty port returned to D3hot. All
60 follow-up samples retained the bonded LG link and ready token,
with no DART interrupts or PCIe root errors. The camera confirmed
both pattern orders and the return to the desktop. GNOME still had
72 Hz HDR active. No HPD cycle, modeset or service restart occurred.

## Preparing the direct LG bandwidth test

The hotplug tests above used the older opt-in software reservation
cap. The next lab build removes it and applies the scoped change from
the direct LG budget branch. No polling or extra PCIe reservations
are in the proposed boot entry. The on-disk device tree remains the
original one. Keep the dock out of this bandwidth comparison.

Lab build 27 completed with the same configuration, exported symbol
versions and device tree as build 26. All 4,941 modules were packaged
and signed. The new kernel has the scoped budget helper and omits
the previous module parameter.

The build 26 display service requires that parameter at startup.
A separate offline check allows a missing parameter only if the
kernel notes match the selected build and the command line has no
stale option. It rejects an explicitly disabled option. The existing
79 tests, eight additional guard tests and five cases with the two
builds' actual kernel notes passed. This check is specific to the lab
service. Hardware validation of the scoped kernel change is pending.

## Direct LG budget test on build 27

The j614c booted with the LG 40WP95C already connected to the front-left
port, with no dock or physical HDMI. The lab kernel combined its existing
display support with the scoped change from `d6f94039ab60` against
Gravity WIP_270-thunderbolt. The previous broad cap and its boot
option were absent.
The live kernel notes matched the selected build.

### Bandwidth accounting

The log shows the LG quirk running on the first router. The video path to
the LG and the USB3 tunnel came up automatically. The
USB4 link negotiated two 20 Gb/s lanes in each direction. The kernel
reported a usable budget of 36,000 Mb/s per direction.

| Kernel log quantity in Mb/s, upstream / downstream | Build 26 with broad cap | Build 27 with scoped cap |
| --- | ---: | ---: |
| USB3 tunnel estimate including PCIe weight | 13,500 / 10,080 | 13,500 / 13,500 |
| Available to a new DP tunnel | 22,500 / 25,920 | 22,500 / 25,920 |
| DP tunnel consumption | 0 / 25,920 | 0 / 25,920 |
| Available to USB3 after DP setup | 36,000 / 10,080 | 36,000 / 10,080 |

Both DP adapters advertised 8,100 Mb/s per lane across four lanes.
The scoped change preserved the original USB3 estimate while allowing
the same downstream HBR3 budget as the earlier experiment. These are
accounting values. This trial did not measure sustained USB throughput.

### Display and login

All 28 receiver read timeouts preceded the single HPD assertion at
11.74 seconds. Receiver capabilities were read 30 ms later. The first
and only external modeset at 13.74 seconds used timing 60 and color
78, 5120×2160 at 71.998 Hz, 10-bit RGB PQ without DSC. The service
reported stable HBR3 at 16.47 seconds. GNOME confirmed BT.2100 at
57.63 seconds. There was no second external modeset, display power
cycle after mode activation, or service restart through login.

The camera confirmed both color bar orders and return to the desktop.
During 60 one-second samples the USB4 speed, lane counts and display
ready token stayed unchanged. The saved HDR layout remained intact.

### PCIe baseline

The original 16 KiB DART range and interrupt-driven hotplug were
active. The three empty LG downstream ports had one bus each, with
2 MiB each of non-prefetchable and prefetchable memory. Legacy I/O
port warnings persisted. No memory window failed to allocate.
The DART fault interrupt and all PCIe root error counters stayed at
zero. This test covers the direct display only.

### Direct reconnect on the same boot

The display service released the route 3.70 seconds after detecting
removal. The USB4 router disappeared and all seven PCI functions in
its domain went away. On return the LG acquired a new router instance.
All seven PCI functions returned. USB3, PCIe, video and both AUX paths
activated automatically.

The scoped quirk ran again. The USB3 tunnel estimate was 13,500 Mb/s
in both directions, and the DP budget was 22,500 upstream and 25,920
downstream. The kernel accounted for 25,920 Mb/s of downstream DP
traffic and left 10,080 Mb/s available to USB3.

| Event after the display service began setup | Seconds |
| --- | ---: |
| HPD asserted | 0.91 |
| First external modeset, timing 60 and color 78 | 2.85 |
| Service confirmed stable HBR3 | 5.64 |
| GNOME confirmed BT.2100 at 72 Hz | 6.66 |

The 15 receiver read timeouts ended before HPD assertion. The display
controller logged one FIFO interrupt during removal and another with
zero clocks before the new modeset. A clock diagnostic seen on the
previous build also appeared. The display came up directly at
5120×2160, 71.998 Hz, 10-bit RGB PQ without DSC. There was no second
modeset, fallback HPD cycle or display service restart.

The camera verified both pattern orders and the desktop. All 60
one-second samples after recovery retained the bonded USB4 link
and the same ready token. No DART faults or PCIe root errors were
recorded.

### USB storage through the LG on build 27

A USB SSD connected to a 5 Gb/s port on the LG. The enclosure used
USB Attached SCSI (UAS). The downstream Thunderbolt dock was absent.

Storage was unstable before the benchmark. Three automatic mount
attempts hit a read timeout at the same sector, the start of the
data partition. Two disconnects produced lost write warnings. A
temporary rule blocked further automatic mounts for the test device.
The last mount was unmounted and a USB reset occurred during the flush.

With the SSD unmounted, a single exclusive, read-only 4 MiB direct
read at an 8 GiB offset also stalled. Eight SCSI requests timed out.
The host reset completed about 34 seconds after the read began and
the SSD disconnected again. The transfer test stopped at that point.
There is no sustained throughput result and no benchmark file was
created.

The LG retained its USB4 connection and GNOME still reported the
72 Hz HDR layout. There was no new external modeset, service restart,
DART fault or PCIe root error. After recovery the camera confirmed
both pattern orders and the return to the desktop. These observations
do not isolate the storage fault or test display stability at sustained
USB load.

### Comparison with USB bulk-only transport

The same unmounted SSD and enclosure remained on the same 5 Gb/s
LG port. The storage interface switched from UAS to bulk-only
transport. The temporary USB storage quirk was cleared immediately
after binding. Desktop automount remained blocked.

One exclusive, read-only 4 MiB direct read at the same 8 GiB offset
returned an I/O error after 33 seconds. Linux reported 24 SuperSpeed
resets and four failed 1 MiB reads. The sustained test was skipped.
The kernel logged cache synchronization failures during driver
transitions. No filesystem was mounted or benchmark file created
during this comparison. The SSD reconnected after UAS was restored
and remained unmounted.

The camera saw both pattern orders during the stall. All 60 one-second
samples showed two 20 Gb/s lanes in both directions, an unchanged
display ready token, zero DART interrupts and zero PCIe root errors.
GNOME retained 5120×2160 at 71.998 Hz with HDR. Both display services
kept running without a restart.

The failure reproduced with both USB storage transports. This result
does not distinguish the enclosure, cable, drive, LG hub or host USB
path. It provides no sustained bandwidth measurement.

### Control with the SSD directly on the laptop

The same SSD and enclosure negotiated 10 Gb/s with UAS on a separate
host USB controller. The LG stayed connected to the front-left port.
The desktop had automatically mounted the NTFS volume read-write.
It was unmounted cleanly and automount was blocked before testing.

The same uncached 4 MiB read at an 8 GiB offset completed in 24 ms.
Through the LG's 5 Gb/s hub path this request had stalled with both
UAS and bulk-only transport. A 30.003 second direct read on the laptop
transferred 26,789,019,648 bytes, averaging 892.89 MB/s (7.14 Gb/s).
The block counters matched the requested byte counts and showed no
writes during either test. No storage resets or I/O errors occurred
on the direct connection.

Both camera patterns appeared during the sustained transfer. GNOME
retained 5120×2160 at 71.998 Hz with HDR. All 42 one-second samples
retained the bonded LG link and ready token. Neither display service
restarted. DART and PCIe root error counters stayed at zero.

This confirms that the SSD can read the tested range on this host.
The controller, hub path and negotiated speed differed between runs.
The direct transfer did not share the display's USB4 link, so it
does not establish the throughput available alongside HBR3.

### Interpreting the storage comparisons

The older 1.71 Gb/s write ran through a PCIe xHCI controller in the
dock. The kernel log links that USB bus to the dock's first PCIe
USB controller. That measurement cannot validate the LG's tunneled
USB3 path. The earlier dock test and the direct laptop control also
used different host controllers despite reusing a USB bus number.

## Additional quirk selection coverage

A separate test-only change on top of `d6f94039ab60` called
`tb_check_quirks()` on synthetic routers before computing the DP
budget. The production driver files were unchanged. The same ARM64
KUnit image ran under QEMU with three root compatible strings.

| Root compatible | Direct matching LG estimate after adjustment | Thunderbolt tests |
| --- | ---: | ---: |
| Generic virtual machine | 13,500 Mb/s | 47/47 |
| apple,j614c | 10,080 Mb/s | 47/47 |
| apple,j614a | 13,500 Mb/s | 47/47 |

A different vendor, an adjacent product ID and an LG behind another
router all left the quirk disabled. These checks exercise matching
and budget calculation only. The virtual machines do not model the
physical Apple controllers or display. The proposed driver change
still has its original 46 tests.

## Overnight suspend with the direct LG on build 27

One s2idle cycle lasted about 9 h 55 min. The kernel reported a
successful resume. The LG briefly lost its DP OUT adapter. When it
returned, the new tunnel again had 25,920 Mb/s downstream available
for DP. Receiver capability reads timed out until the existing wake
service cycled HPD once. The tunnel then reported 25,920 Mb/s consumed.

The display controller first selected 5120×2160 at 30 Hz in SDR.
HBR3 stabilized about 15 seconds after resume. The controller switched
to 10-bit PQ without DSC and GNOME confirmed 5120×2160 at 71.998 Hz
in BT.2100 at about 18 seconds. Recovery required no user action.
This test exercised the lab wake service as well as the kernel.

A camera confirmed two pattern changes and the return to the desktop
after recovery. All 60 one-second checks showed two 20 Gb/s lanes
in each direction and zero PCIe root errors and DART fault interrupts.
An unmounted SSD on a separate laptop port retained its block counters.
This run did not exercise USB storage traffic through the LG.

## Rebuilt LG tunnel with the fast wake option on build 27

One 138-second s2idle test with the opt-in service reproduced the
overnight failure. The display controller failed to prepare the link.
The LG router remained present while its DP OUT adapter disappeared
and returned. Both runs used the same kernel and attached display.
Times below are seconds from kernel suspend exit.

| Event | Overnight baseline | Fast wake trial |
| --- | ---: | ---: |
| Video path activated | 3.65 | 3.65 |
| HPD lowered | 9.59 | 5.55 |
| HPD raised | 10.25 | 6.21 |
| First active mode | 12.21 (30 Hz SDR) | 8.18 (72 Hz HDR) |
| Active 72 Hz HDR mode | 16.38 | 8.18 |
| GNOME confirmed BT.2100 | 18.01 | 12.01 |

The trial kept the validated profile through one HPD cycle. Receiver
capability reads timed out 34 times, down from 87, and completed
24 ms after HPD went high. DP consumed 25,920 Mb/s downstream.
The only active modeset was 5120×2160 at 71.998 Hz with 10-bit PQ
and no DSC. These timestamps measure software events. The camera
confirmed changing video later and did not time the first visible frame.

All 60 one-second checks passed with two 20 Gb/s lanes each way,
zero PCIe root errors and zero DART fault interrupts. The separate
unmounted SSD's block counters were unchanged. The usual service
was restored after the trial. One run exercised this specific failure
path. Long sleeps and retained tunnels still need testing with the option.

## Retained LG tunnel with the fast wake option on build 27

During a second test with the same temporary service, systemd spent
9.84 seconds in the suspend operation. The DP OUT adapter stayed
available. There were no receiver read timeouts or HPD cycles.

The display controller logged 5120×2160 with 10-bit PQ and no DSC
0.26 seconds after suspend exit. It reported a connected tunnel
during that modeset. There was no 30 Hz mode. The service checked
the stream after its four-second adapter settling delay and published
readiness at 5.44 seconds. GNOME confirmed 71.998 Hz and BT.2100
at 6.00 seconds. The confirmation time includes software checks.
The first visible frame was not timed.

The camera later verified two color changes and the return to the
desktop. All 60 one-second checks passed with two 20 Gb/s lanes each
way and zero PCIe root errors and DART fault interrupts. The normal
service resumed ownership without another modeset.

The two trials cover one retained and one rebuilt tunnel. They do
not establish a sleep duration threshold or long-term reliability.
