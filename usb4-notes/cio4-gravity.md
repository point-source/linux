# For Humans — DisplayPort tunnel integration on Gravity CIO4

This is an experimental arm64 build for QEMU. Do not install it on a
laptop. The clock code has no hardware validation on this base. The
desktop policy, display controller integration and display quality tests
remain separate work.

## What is in this branch

The integration base combines these GravityLinux/linux tips.

| Topic | Revision |
| --- | --- |
| WIP_160-usb | 974ecdb6f984 |
| WIP_170-atc | eefb8f105811 |
| WIP_260-spmi-typec | 674fffe840e9 |
| WIP_270-thunderbolt | bfaa5a2ac960 |

The first change applies the same bandwidth accounting patch as the
standalone dp-link-budget topic. The second resolves the actual DP OUT
from a host DP IN under the domain lock. KUnit covers direct and chained
outputs, missing paths, the wait for receiver negotiation, an incorrect
root or input, disconnection and removal. A two-display test checks
that each input resolves its own output. Unplugging a router beyond
the dock must leave the display on the dock itself reachable.

The clock experiment requires the NHI and CIO4 PHY built in. Its
single dp_tunnel option defaults to off and is read-only at runtime.
The driver checks the measured front-left controller on j614c, power
links, active route, adapters, PHY mode and register ranges. The
initial clock supports HBR2 and HBR3. It passes a limit of one, two
or four lanes to the transmitter. A downstream monitor or dock model
never selects a clock. The DP IN address and PLL sequence still need
a hardware resource binding and driver-owned sequencing before
general use.

The branch also includes the two changes from usb4/tmu-start. New
bonded USB4 links starting in HiFi-Bi mode inhibit time sync at
both ports before posting the time. The parent responder is ready
before the child starts sending requests. Discovery and restore keep
their existing sequence.

The usb4/dp-static-budget change checks for exhausted bandwidth
in the direction of the video stream before creating a new static
tunnel. A zero limit can otherwise skip capability reduction.
The check leaves room for dynamic allocation and preserves the
legacy path. The KUnit case covers both video directions.

No lab timing pulses, downstream control overrides, desktop service or
manual link-rate override are part of this integration.

## Host source preparation

Some display sources need to start before the receiver signals
DPRX_DONE. On a new host DP tunnel the connection manager notifies
the NHI after enabling the paths and adapters, while receiver polling
is pending. The domain lock serializes this notification with teardown.
The driver receives a port number and an activation cookie. No borrowed
adapter pointer crosses the callback boundary. Loss revokes the cookie,
including when domain removal leaves a working tunnel programmed.
Discovery of existing video does not start preparation.

When enabled, CIO4 records the cookie for its measured host input
and offers it to the display driver through the connector. The
notification alone leaves hardware untouched. The consumer calls
tb_dp_source_prepare() with this ID and dedicated work for physical
path loss. Without a consumer the clock stays idle.

The connection manager takes a reference to the domain, drops the
source list lock, takes the domain lock and looks up the ID again.
Only the original tunnel with active paths and a pending receiver
can reach the host hook. The hook checks power, route, both adapters,
receiver state and rate again before programming the clock. Starting
the hook consumes this activation, even on failure.

The connection manager attaches the work before releasing the domain
lock on success. Removal of the corresponding path queues it once.
Suspend, shutdown and unrelated removals must not withdraw live
video. The consumer checks its subscription between firmware calls.
That check is a snapshot. Loss can race a call in progress, so the
consumer must serialize withdrawal with the result of the call.
Detach with tb_dp_source_unwatch() outside locks needed by the work.

Initial preparation leaves the input event and status words untouched.
The previous lab sequence sampled both words and wrote both back.
That could acknowledge a pending event before its owner handled it.
A local in-memory replay of the initialization block tried all pairs
of eight-bit values in the two words. Before the change, the block
read and wrote both words for every pair. Afterward it accessed neither.
This tests software access order only. The effect on real receiver
negotiation remains unmeasured.

The host hook now returns the connector and local DP input for the
prepared activation. The consumer passes a tb_dp_source_route and
must put its connector reference on success. Consume it after the
domain lock is dropped. A reference keeps the node alive but cannot
guarantee that the activation remains current.

The matching display driver selects the crossbar, issues transmitter
requests and handles HPD. Firmware waits stay outside the domain
lock. The host has no separate userspace preparation path.

## Controller and stream ownership

The source now receives the original activation ID on stop. The
lifetime test injects an old stop after publishing a replacement on
the same input. The replacement keeps its ID. Omitting the ID
comparison breaks this case. This test checks a potential race under
simulated reuse. It does not show a physical link failure.

The lab resolves a PHY from the ACIO node via the USB-C connector.
The first link goes from ACIO port 1 to connector port 2. The second
goes from connector port 1 to PHY port 0. Both must point back.
The measured host, PHY resources and adapter restrictions still apply.
Do not infer the display engine, DP input or clock resource from a
port number.

An offline audit of nine T6040 and T6041 board configurations from
Gravity bits/000-devicetree at e8d0a02f0a38 found 24 enabled paths
and three disabled controllers. All enabled paths had matching PHY
links. Six had no direct DCP assignment through the connector. Even
where the controller and PHY matched, the assigned display stream
could vary by board.

A local arm64 virt fixture used three independent synthetic graphs,
15 broken or disabled variants and a missing host. Only the three
complete graphs returned their expected devices. The test ran with
KASAN and lockdep. It never called clock preparation.

The separate usb4/dp-crossbar branch starts at Gravity bits/200-dcp
d6ebd54fbec7. It reserves a stream across sibling T6040 crossbars
before programming the output and keeps the reservation through
disconnect. Its KUnit tests use the mux core and simulated hardware.
Set MUX_CORE, MUX_APPLE_DPXBAR, KUNIT and MUX_APPLE_DPXBAR_KUNIT_TEST
to y to run the apple-display-crossbar suite. Combining the two
topics in a scratch build passed 51 Thunderbolt and three crossbar
tests on virt with and without KASAN and lockdep. The crossbar topic
does not add a firmware consumer to the Thunderbolt driver.

## Build prerequisites

The four tips alone lack two RTKit calls used by the standalone CIO4
and Apple Thunderbolt drivers. The build below applies three existing
Gravity changes from bits/010-soc in order, including the dependency of
the early crash log change. These patches stay outside the display
commits. Use a clean disposable checkout of this branch. Skip these
patches on a distribution tree that already supplies them.

```bash
set -euo pipefail
test -z "$(git status --porcelain)"
git fetch --no-tags https://github.com/GravityLinux/linux.git bits/010-soc
for rev in 65edc0a9c9e176e6049088accfd933686fe81e94 \
           8d9d1c93303b3e9abd52ed2ac74e96edfc3b5aea \
           08595abb7f848a34ad86b087f2609b272dad35f5
do
    git show --format= "$rev" | git apply
done
```

## Reproduce the arm64 tests

Run on an arm64 Linux build host with QEMU. Use a fresh output directory.
The first block builds the kernel and boots it in QEMU only.

```bash
out=$(mktemp -d)
cat > "$out/.config" <<'CONFIG'
CONFIG_ARCH_APPLE=y
CONFIG_MODULES=y
CONFIG_PCI=y
CONFIG_DRIVER_DEFERRED_PROBE_TIMEOUT=0
CONFIG_SERIAL_AMBA_PL010=y
CONFIG_SERIAL_AMBA_PL010_CONSOLE=y
CONFIG_SERIAL_AMBA_PL011=y
CONFIG_SERIAL_AMBA_PL011_CONSOLE=y
CONFIG_HW_RANDOM=y
CONFIG_USB=y
CONFIG_TYPEC=y
CONFIG_MAILBOX=y
CONFIG_APPLE_MAILBOX=y
CONFIG_PHY_APPLE_ATC=y
CONFIG_USB4=y
CONFIG_USB4_KUNIT_TEST=y
CONFIG_USB4_APPLE_SOC=y
CONFIG_EFIVAR_FS=y
CONFIG_KUNIT=y
CONFIG
make ARCH=arm64 O="$out" olddefconfig
grep -qx CONFIG_PHY_APPLE_CIO4=y "$out/.config"
make ARCH=arm64 O="$out" -j8 Image.gz
qemu-system-aarch64 -nodefaults -m 1024 -machine virt -cpu max -accel tcg \
    -kernel "$out/arch/arm64/boot/Image.gz" -nographic -serial stdio \
    -append 'kunit.enable=1 console=ttyAMA0 kunit_shutdown=reboot' \
    -no-reboot | tee "$out/kunit.log"
grep 'thunderbolt: pass:51 fail:0 skip:0 total:51' "$out/kunit.log"
```

A second build checks the module configuration. The clock interface is
intentionally absent from this configuration.

```bash
mod=$(mktemp -d)
cp "$out/.config" "$mod/.config"
scripts/config --file "$mod/.config" -m PHY_APPLE_CIO4 -m USB4 \
    -m USB4_APPLE_SOC -d USB4_KUNIT_TEST -d KUNIT
make ARCH=arm64 O="$mod" olddefconfig
make ARCH=arm64 O="$mod" -j8 vmlinux modules
```

All 51 tests passed with the virt machine and with two variants that
added apple,j614c or apple,j614a to the root compatible list. These
variants only change machine identification. Built-in and module
builds passed with the RTKit prerequisites above. The module build
omits the experimental clock interface.

A fresh virt run with the scoped preparation changes passed all 51
tests with KASAN and lockdep enabled. The source tests reject a stale
request after input reuse, invalid paths, a completed receiver and
a canceled receiver. They also check a failed hook, unsubscribe,
rate changes, duplicate requests and delivery of a single unplug.
The built-in and module configurations both compiled.

QEMU does not model CIO4, the physical DP clock, Thunderbolt traffic
or a monitor. A live test still needs direct and docked paths, unplug,
resume, image checks and simultaneous USB data transfer.

### For Humans — host wiring build checks

The host wiring changes passed all 51 Thunderbolt tests with KASAN
and lockdep on arm64 virt. An additional four mux tests from the
DP integration lab passed in the same guest. The host, PHY, USB4 and
mux drivers also built as modules. This checks the host side of the
interface. The guest has no physical display controller or DP link.

### For Humans — rechecking the receiver before HPD

The source consumer can revalidate a prepared input after a
sleeping display request. The connection manager looks up the
same activation and loss subscription under the domain lock.
Completed, canceled or invalid paths fail the check. The host
rechecks its active power links, both adapters, video hop,
four-lane rate and the pending receiver. This path only reads
configuration and never repeats preparation. The caller must
still handle loss after the check returns.

The arm64 guest passed 51 Thunderbolt tests and four crossbar
tests with KASAN and lockdep. Module builds passed. An additional
local harness exercised the host validation functions with 8,223
synthetic cases covering link rates, lane counts, video hop IDs,
inactive domains, adapter state, invalid offsets, transport
errors and receiver completion. Physical behavior remains to be
verified on the lab platform.

### For Humans — reporting prepared link limits

The host returns the maximum per-lane signaling rate in Mb/s
and lane count for the prepared DP input. The display driver
needs both values before advertising transmitter capabilities.
They apply to this activation only. The negotiated stream can
use a lower rate. A failed preparation publishes no usable route.

The current CIO4 path accepts HBR2 or HBR3 on four lanes. The
pre-HPD check still compares both adapters with the prepared
input. This change does not expand that set of host configurations.

The updated source lifetime test checks delivery of both fields.
All 51 Thunderbolt tests and four companion mux tests passed in
an arm64 guest with KASAN and lockdep. The built-in and modular
configurations compiled. A separate host harness exercised 96
preparation cases, including clock and transport errors. Physical
testing of a lower-rate receiver remains open.

### For Humans — an optional notification for new display paths

When the destination is waiting for DPRX, the Apple host can offer
a new source ID to a listener for that connector and local input.
This requires dp_tunnel and the supported first input. An offer
can wait for a late listener while receiver negotiation is pending.

Registration never replays discovery or adopts a running tunnel.
The connection manager queues work during publication. The worker
drops the source registry lock before calling into the display
driver. Preparation checks the ID again under the domain lock.
A replacement can supersede an offer, including while an older
callback waits for the domain. The consumer can stop listening and
drain startup work independently of a prepared path's loss work.

The companion lab changes build on the four Gravity WIP branches.
All 52 Thunderbolt and four crossbar tests passed in a virtual
arm64 kernel with KASAN and lockdep. The listener test covers a
duplicate subscriber, mismatched connector or input, a stale ID
at preparation, a replacement and loss after unregister. The
modular build also passed. This is an experimental interface.

### For Humans — a monitor can disappear while the dock stays attached

A prepared input has a loss subscription. On removal of a router the
connection manager already matched that port against the tunnel paths.
When only the DP OUT disappeared, it retired the activation ID silently.
That could leave the transmitter waiting for a withdrawal that would
never happen. The connection manager now identifies the lost adapter
on DP resource removal and on failure to read the bandwidth of a new
tunnel. The same path check covers the input, the output and the link
to a removed router. Planned suspend and shutdown remain separate.

The public arm64 guest passed 52 USB4 and four crossbar tests with
KASAN and lockdep. The built-in and module configurations compiled.
The source lifetime and listener tests cover the two endpoints,
duplicate removal, a port on a different branch and a planned stop.

A separate local guest combined this change with the queued reconnect
work in the display driver. Its test harness used the connection
manager's port selection, source retirement and display workers. It
skipped actual deprogramming and simulated the firmware, mux and sink.
Before the change all four cases retired a prepared ID without
withdrawing HPD. Afterward each withdrew it once and waited for
scanout completion before releasing the route to a replacement.

- DP OUT removal with the dock still connected
- DP IN removal
- Receiver negotiation timeout
- Failed bandwidth read on activation

Both controls stayed silent. All 22 combined cases passed. Physical
validation still needs a dock with a separately removable display.

### For Humans — sharing the domain mutex during receiver discovery

A source driver can need the domain mutex twice before HPD. On the
first direct automatic attachment, validation entered the host driver
20.542 ms after entering the connection manager. The DPRX worker had
entered a 25 ms polling window about 5 ms before validation. Those
entries suggested contention without measuring lock ownership.

The experimental change applies when a listener has been offered the
input. Sample once and schedule the next check after 25 ms. Retain
the original zero-timeout path, the existing deadline and the slower
50 ms interval after the initial window of an indefinite wait. The
worker takes the same references and honors cancellation under the
same lock. A single configuration transaction can itself block.

An isolated arm64 guest ran the two worker bodies with simulated
receiver reads and real workqueues, source preparation and validation.
The validation test started after the first read, with a short sleep
to model firmware work. Four runs per configuration gave these ranges.

| Timer and page size | Earlier validation time | Single-read validation time |
| --- | ---: | ---: |
| 250 Hz, 4 KiB | 17.197–21.250 ms | 0.181–0.219 ms |
| 1000 Hz, 16 KiB | 19.835–23.585 ms | 0.185–0.858 ms |

Additional cases covered cancellation of pending and running work,
read errors, early and late readiness, finite and zero timeouts,
reference balance and a missing listener offer. Both guests passed
under KASAN and lockdep. The uninstrumented built-in configuration
passed 52 USB4 and four crossbar tests. The module build passed too.

A separate virtual-clock comparison ran 30,000 matching schedules
with receiver readiness inside the normal negotiation window. It
varied the read duration, timer granularity, jitter, source start
and receiver delay. Mean reads fell from 1200.5 to 57.8. Activation
averaged 12.97 ms earlier, but 9603 cases finished later, by up to
32.95 ms, because the sample phase changed. Another 3000 late-source
cases exercised the slower interval. The simulated distribution is
not a prediction of desktop latency. Measure the same intervals
on hardware before attributing a visible improvement to this change.

### For Humans — receiver polling on hardware and late driver registration

On build 49 the direct USB4 path reached the host validation function
one microsecond after entering connection manager validation. The
receiver worker made 21 reads before completion. Consecutive reads
were 25.172 to 27.009 ms apart. Three later bandwidth reads came from
other callers. Source publication to HPD took 6.215 ms. This single
attachment had a listener at publication time.

The next change covers the reverse probe order. With the previous
code, publishing the input before registering the display driver
left the receiver waiting. The test timed out without a callback.
An unmatched opt-in offer now holds a connector reference. When a
listener registers it must still match the input on an activating
tunnel. The worker takes a domain reference, drops the registry
lock and rechecks both the path and the listener before dispatch.
The display still has to prepare and validate that specific ID.

An isolated arm64 guest ran the source and display workers with
simulated hardware. All 64 late registrations started once. Another
112 cases covering ineligible paths were silent. With the worker
paused before taking the domain lock, 96 interleavings covered
removal, replacement, completed or canceled discovery and unbind
followed by registration. The 48 eligible inputs each prepared and
released once. The guest used KASAN and lockdep.

This check leaves active and firmware-discovered tunnels alone.
Testing the late path on hardware requires observing the offer
before the display listener registers and the receiver completes.

### For Humans — reduced DP lane counts

The connection manager can grant a smaller link than either adapter
supports. With HBR3 x4 adapters and 12960 Mb/s available it picks HBR3
x2. Rejecting every grant below four lanes prevented the automatic
source from using this path. The host now gives the transmitter the
actual remote limits. The rate and DP lane count must both survive
the clock and pre-HPD checks. These limits are distinct from the
number of USB4 lanes and from the stream that eventually trains.

A CPU-only test used the Linux bandwidth selector, adapter capability
decoders and host preparation code with simulated port reads and
clock calls. It covered each integer budget from 1296 through 25920
Mb/s with an HBR3 x4 input and six output limits. Of 147750 cases,
94612 HBR2 or HBR3 results were previously rejected for lane count.
All those results now reach the transmitter interface. The 35856
results below HBR2 remain outside the supported clock settings.
The cases are a parameter sweep, not a distribution of real devices.

The built-in and modular ARM64 configurations compiled. The public
KUnit guest passed 53 Thunderbolt and four crossbar tests. A separate
KASAN and lockdep guest passed 114 tests including ten simulated
display activations at different limits. Across all 24 lane-only
changes before clock or HPD, no HPD assertion was issued. The
transmitter callbacks and color selection also passed a separate
check using simulated link requests and Linux DP bandwidth helpers.

The physical run on build 50 used the earlier four-lane code.
One- and two-lane operation still need physical validation. The clock
sequence, USB4 lane configuration and generic bandwidth preference
stayed the same.

### For Humans — choosing a usable reduced capability

USB4 Specification 2.0, Table 10-8, and the Connection Manager Guide,
section 6.2.1, describe the 8b/10b bandwidth calculation. Linux orders
the possible caps by payload. A host clock can impose an additional
constraint on which of those caps can start a transmitter.

| Available Mb/s | Original reduction | Preferred limit | Payload Mb/s |
| ---: | --- | --- | ---: |
| 12960 | HBR3 x2 | HBR3 x2 | 12960 |
| 8640 | HBR x4 | HBR2 x2 | 8640 |
| 5184 | RBR x4 | HBR2 x1 | 4320 |
| 4319 | RBR x2 | RBR x2 | 2592 |

The examples use HBR3 x4 adapters. On the last row the connection
manager keeps the usual fallback. The Apple clock path still rejects
that limit. A cap describes the input before training. The receiver
can negotiate a different, lower rate.

Repeating the integer sweep above recovers 17712 of the 35856 cases
below HBR2. All remaining cases in that sweep have less than 4320
Mb/s available. A separate comparison used the old and new exchange
functions with simulated adapters. It varied both endpoint limits,
the selected input, host and remote routers, clock opt-in, allocation
mode and extended rates. The default choices, transport failures,
unrelated fields and legacy router cases matched the old function.
No new exchanges failed.

The built-in and modular ARM64 builds passed. The public guest ran
54 Thunderbolt and four crossbar tests. A second KASAN and lockdep
guest passed 116 tests. These included 18 positive display cases,
24 lane changes during preparation, and eight budgets too small for
the available clocks. None of the latter two groups asserted HPD.
The new reduction preference still needs a physical constrained path.

### For Humans — both adapter limits before training

When there is enough bandwidth, the connection manager copies the
DP OUT capability without reducing it. The local input can support
a lower rate or fewer lanes. Section 6.2.1.2 of the USB4 Connection
Manager Guide distinguishes the initial adapter limits from the later
receiver result. A local HBR2 x4 input and an HBR3 x2 output allow
at most HBR2 x2 before receiver discovery.

The host reads the two adjacent capability words together and checks
the effective rate and lane count at each preparation boundary. The
number of configuration requests stays the same. A local input may
support extended rates even while using its 8b/10b capability. This
first version still rejected any remote UHBR advertisement. See
the later compatibility test for automatic links.

A CPU-only test paired all four legacy rates and three widths at
each end. The remote-only code reported at least one limit above the
local input in 54 of 144 cases. The updated path stayed within both
limits. The simulated transmitter started on the 36 combinations
within the available clock range. The other 108 were rejected before
HPD. In addition to malformed encodings, the tests included 120
changes to an effective limit and 432 configuration read errors.

Built-in and modular ARM64 builds passed. The public guest passed
55 Thunderbolt and four crossbar tests. A separate KASAN and lockdep
guest passed 118 tests including all 144 adapter pairings. A separate
callback test covered 2016 rate and lane requests in pairs and checked
the resulting color budget. The two-word capability read and smaller
links have not yet been exercised on hardware.

### For Humans — Initial clock with allocation support

A DP IN capability bit says the adapter supports DP bandwidth
allocation. The transmitter still has to opt in later. The earlier
clock preference skipped every allocation-capable input when the
connection manager used its default settings. That could prevent
the initial display source from reaching negotiation.

For example, the second path in USB4 Connection Manager Guide
section 6.2.1.1 has 10,080 Mb/s available. A host that can start
only at HBR2 or HBR3 can use HBR2 x2 for this case. HBR x4 reserves
the same 8,640 Mb/s but fails the clock check. Apply the host
preference during the initial exchange in both configurations.
Leave the non-reduced rate, lane count, estimate and initial zero
allocation alone. See USB4 Specification 2.0, sections 10.4 and
10.7.1 for the ordering.

A simulated path with allocation support covered every integer
budget from 0 through 25,921 Mb/s and all 144 endpoint pairs at
legacy rates. Of 3,732,768 comparisons, 41,904 previously rejected
cases reached a supported clock. The reservation stayed equal in
30,240 and shrank in 11,664. Initial limits matched the same host
with allocation disabled. Both versions returned the same errors
at 98 injected failure points. Additional controls covered other
hosts, disabled preferences, downstream inputs and extended rates.

The ARM64 KUnit guests passed, including the second path case.
Build 50 uses static allocation. No physical dynamic allocation
or simultaneous display test is implied.

### For Humans — Receiver timeout and host activation

The DPRX worker decides on failure under the domain mutex. It drops
the mutex before invoking the tunnel callback, which takes the same
mutex for teardown. A display can become ready during that interval.

An ARM64 guest held the callback at entry, after the final receiver
check. It used real workqueues and locking, with simulated receiver
reads, display commands and mux operations. With the normal 12 second
deadline, finishing a native display disable at that point allowed a
new preparation and HPD assertion on the failed tunnel. Retiring the
ID at the decision instead prevented both operations.

The same ordering covered a late listener, a terminal read error, a
zero timeout and a display request in progress. An already prepared
source got one withdrawal. A receiver ready at the final read, one
recovering from a read failure and one in the slow indefinite window
all kept their source. The combined guest passed 155 tests under
KASAN and lockdep. The unmodified timeout and the gap after a failed
read are distinct from reconnect behavior on subsequent attachments.
The live build uses an indefinite wait and did not test this change.

### For Humans — Pairing after a receiver timeout

Connection Manager Guide sections 5.4.1.1 and 5.4.2 describe how
to check input availability and pair resources. The previous host
path lost the input after a receiver timeout. In the guest a sink
disconnect and reconnect, removal and return of the router, and
a different output after router removal all left the input
unlisted. None caused a new input notification.

The CM remembers that a host offered the timed out input. A new
output can prompt a router availability query if there is no old
output waiting to pair. A host input event clears the marker. The
normal pairing and allocation checks still apply. This deliberately
leaves the old pair alone while a failed sink is still available.

Nineteen guest cases exercised the CM list logic with synthetic
ports, availability replies and a recording substitute for tunnel
creation. These included a delayed display listener, active and
unused second outputs, unavailable inputs and duplicate output
notifications. Each of the three original failures now reached
one pairing. Twelve duplicates added no requests. The test
observes pairing decisions only. New link training, simultaneous
scanout and actual input availability still need hardware tests.

### For Humans — Two displays sharing a link during receiver discovery

The USB4 Connection Manager Guide sections 6.2.1.1 and 6.2.1.2 use
the lower link rate and lower lane count of the two adapters at
startup. The manager can limit the output capability it copies to the
input. Once the receiver has been read, the common capability or the
active allocation determines the charge.

In an ARM64 guest, a pending HBR2 x2 input paired with an HBR3 x4
output used to leave only 10080 Mb/s of a 36000 Mb/s budget for a
second stream. With the initial limits saved, the first stream
reserves 8640 Mb/s, leaving 27360 Mb/s. This allows the second pair
of HBR3 x4 adapters to retain their full limit. Two HBR3 x4 pairs
still leave 10080 Mb/s after the first reservation. Another case
paired HBR3 x1 with HBR2 x4 and reserved 4320 Mb/s. Taking the lower
of two bandwidth products would have reserved too much.

The guest used the kernel path allocator and connection manager
bandwidth walk with simulated register operations and link budgets.
All 29 cases passed under KASAN and lockdep. The old code failed
11 cases, including a configuration timeout and a changing sample
where the ready bit and rate came from different reads. Rechecking
a path after the ready bit clears uses the initial limits again.
Discovered paths without those limits retain the remote fallback.

A separate comparison swept 5297616 combinations of limits, host
policy, direction and budgets. Exchange decisions were unchanged.
The 5106816 successful exchanges agreed with an independent check
of the initial charge. After receiver completion the old and new
results agreed on 10213632 static samples and 9184 allocation
samples, including granularity rounding. These are software checks.
Actual shared-link throughput and dual scanout remain untested.

### For Humans — DP Hop IDs on older adapters

Older Thunderbolt DP adapters need the video and AUX Hop IDs
programmed before enable. USB4 fixes these IDs in hardware.
The previous activation path ignored a failed configuration read
or write on either older adapter. In the guest both adapters then
enabled and receiver polling started.

An ARM64 guest simulated the adapter configuration space and
tracked enable, receiver polling and path cleanup. The cases
covered a legacy pair, a USB4 pair and each mixed direction, with
timeouts on reads and I/O errors on writes. All 28 cases passed.
The eight Hop ID errors now return the original error before either
adapter is enabled. All three paths unwind. A USB4 pair still skips
both Hop ID writes. A live dock test is pending. This does not
explain a display fault after a successful connection.

### For Humans — Interrupted path setup and reuse

An ARM64 guest allocated three-hop video and AUX paths and supplied
in-memory router configuration operations. With 18 video buffers
already reserved on each of two lane adapters, a failed final hop
read used to leave two entries enabled and 36 buffers reserved on
each adapter. The failed path was marked inactive, so normal tunnel
teardown skipped it. Rolling back the attempted hops and the entire
new buffer reservation restored the previous 18 buffers per adapter.

USB4 section 5.4.1 and the Connection Manager Guide section 5.2.2
require draining pending packets and waiting at least two microseconds
before reusing an entry. A disabled entry can still have packets in
flight. The guest checked a delayed drain, a permanently pending
entry, stale enabled entries, field preservation and a failed write
that had already reached the simulated router.

The combined run passed 71 cases under KASAN and lockdep. These
included 24 PCIe, USB3 and DMA cases checking path configuration in
both directions. No data transfer was measured. For three already
idle hops, configuration reads fell from six to three per path with
three writes in both versions. The full DP tunnel saved nine reads
in this topology. That count excludes separate buffer operations.
The actual effect on startup time and behavior on a real dock still
need measurement.

### For Humans — Buffers on each hop of a DP path

USB4 table 5-14 and Connection Manager Guide section 5.1.4 give
each router a main-link minimum and an AUX minimum. A route can
have spare bandwidth but lack the required buffers on one hop.

Two new KUnit tests failed before these changes. A full intermediate
router admitted a new stream, and a 60-buffer lane promised 67
buffers for control, USB3, a display and PCIe before considering
host-to-host traffic. The simulated single lane now assigns 2 to
control, 14 to USB3, 18 to video and 1 to AUX, leaving 25 for PCIe.
A second stream is refused. The dock test also checks that after
a failed allocation the next attempt with a free slot can reuse
the same path. Existing streams are counted once on discovery.

The distribution between optional protocols is a policy choice.
Keep the previous preferred allocation when it fits. Otherwise
reserve one display if the USB3 allocation and PCIe minimum fit
beside it. This can reduce PCIe and host-to-host credits on a
constrained link. No live paths are resized.

An independent check of the credit helpers covered 1556352 cases
with 2 to 260 total buffers and different combinations of allowed
protocols. Of the 920640 cases with video enabled and a nonzero
main-link minimum, 819900 could reserve a stream and 100740 had
no room. The simulated allocation stayed within the budget in
each case. Real concurrent traffic on a narrow link remains to be
tested.

### For Humans — HBR2 and HBR3 with an UHBR-capable output

The remote adapter can advertise both 8b/10b and 128b/132b rates.
USB4 section 10.4.4.5, table 10-13, reports the ordinary legacy
rate separately from the higher rates in the tunneling fields.
Advertising an extended rate does not select that rate.

The automatic host now uses the 8b/10b fields for initial clock
setup even with an UHBR-capable output. It still accepts only HBR2
and HBR3 at this boundary. The transmitter gets the lower adapter
limits, and later commands remain bounded by the prepared route.
An output claiming UHBR13.5 or UHBR20 without mandatory UHBR10
is rejected.

A software replay covered 36 supported rate and lane combinations
with four sets of higher-rate flags. The display driver rejected
all three UHBR rate codes. Across 11088 rate and lane command pairs,
invalid commands and disconnects left no display budget. Tests
also covered 480 changes to limits, 1728 failed reads and 432
premature receiver completions. The two extended KUnit cases
failed on the previous code and passed after the change.

A separate exchange sweep preserved all optional output bits and
allocation-mode setup. With 8640 Mb/s available and two full HBR3
adapters, the automatic path selects HBR2 x2 even if the output
also advertises UHBR. This needs a physical dual-capability adapter
test. The lab has no UHBR clock or 128b/132b transport support.

### For Humans — DisplayPort shutdown order

The USB4 Connection Manager Guide, section 5.4.3.4, disables DP OUT
and then DP IN. The main path goes first, followed by AUX from the
display and AUX toward the display. AUX RX at the host is the guide's
DP OUT AUX path. Setup uses the opposite AUX order. USB4 section
10.4.3.5 leaves router behavior undefined if the source HPD clear
precedes path teardown.

An input error used to skip output shutdown altogether. Both ends
now get independent attempts. On older adapters the driver clears
the programmable Hop IDs only after disabling that adapter. The
existing source HPD clear follows the path loop. This orders the
requests. An unreachable router or a hop that fails to drain can
still prevent complete cleanup.

An isolated arm64 guest recorded calls with simulated ports and
paths. The original code passed two non-display controls and
failed 17 DisplayPort sequences. All 19 passed after the change,
including partial discovery, missing output, errors at either end,
mixed generations, bandwidth mode and recycling old paths. The
28 setup and rollback cases still passed with simulated adapter
configuration space. These tests cover ordering only. They do not
measure physical HPD or prove a dock can reconnect.

### For Humans — shared bandwidth and the adapter's grant

In DP bandwidth allocation mode a 17280 Mb/s HBR2 x4 link can
receive a grant of 17500 Mb/s with a 250 Mb/s granularity. The
extra 220 Mb/s encodes the maximum. It cannot carry more video.
The old code admitted this request with 17280 Mb/s available but
subtracted another 220 Mb/s from an empty group. With the same
grant in place, a rejected increase could return 17250 Mb/s after
the unrounded value was converted back to adapter units.

The group and link transition calculations now use the link's
actual capacity. A failed change leaves the group intact, including
the release timer. If USB3 has given up bandwidth, an unsuccessful
link transition also runs the normal reclaim step. The driver keeps
an existing allocation in the adapter's exact units for rollback.
This avoids one redundant maximum calculation per managed request.
See USB4 sections 10.7.2 and 10.7.3 and the Connection Manager
Guide section 6.2.1.3.2.

An arm64 guest exercised the driver with simulated grants and
link transitions. Group cases went from 9 to 15 to 21 of 21.
Grant recovery cases went from 9 to 17 of 17. A separate arithmetic
sweep over 6870560 cases in both directions found 35744 negative
group balances before the changes and zero afterwards. Across
900032 cases with quantized grants, mismatches fell from 5220 to
zero. These are synthetic boundary and fault tests. They include
extended rate calculations without driving extended clocks. The
direct display test used fixed link budgeting. No physical
allocation-mode or multi-display test has been performed here.

### For Humans — bandwidth estimate range

USB4 section 10.7.2.1 and Connection Manager Guide section
6.2.1.3.1 include unallocated path capacity in the estimate.
ADP_DP_CS_2 has eight bits for this field. With 250 Mb/s units
the largest value is 63.75 Gb/s. In an emulated configuration
space a 64 Gb/s estimate wrapped to zero, 72 to 8 and 108 to
44 Gb/s. Capping a preconfigured estimate prevents wraparound
but can still underreport capacity.

During setup choose units covering the DP capabilities, the
current estimate and the path when competing traffic leaves.
Cached link speeds give a conservative bound, allowing three
transmit lanes. A Gen 4 path can use 500 Mb/s units even for
an HBR3 source. A slower hop can keep 250 Mb/s units. Coarser
units can increase rounding of individual allocations. No
change to the rate or lane count is implied.

The guest tests went from 5 to 7 to 11 of 11. The last run
covered both directions, a busy path that later became idle,
mixed links, the field limits and read and write failures.
Three updates with two distinct values took three reads and
two writes instead of six reads and three writes. The in-tree
granularity test requires no hardware. This is allocation-mode
coverage in software. The direct display trial did not use
allocation mode.

### For Humans — validate the connector before an offer

The host used to follow one remote endpoint to decide where
to offer a source. The PHY later checked both directions of
the Thunderbolt and SuperSpeed links. This could wake a display
engine for a path the PHY would refuse. Even the PHY lookup
accepted a disabled port or the first of multiple endpoints
on a link that must be point to point.

Use the same two reciprocal links for the offer, preparation
and PHY lookup. Require a single usable port and endpoint for
each end and check the ports containers where present. Do not
require the PHY driver to have probed to identify the connector.
Selection still needs the bound driver, measured hardware
resources, active tunnel, power and matching activation ID.

The arm64 guest checked 49 synthetic graphs and 30 paths
derived from ten saved Linux board configurations. Only the
relevant topology was copied into the guest, with dummy router
and PHY devices. The original offer predicate accepted 37
invalid synthetic graphs. The original PHY lookup accepted
15. Neither count indicates that a physical clock was driven.
Both lookups now match all 79 expectations. They retain all
27 enabled board paths and reject all three disabled routers.
The 69 existing public guest tests also passed with KASAN
and lockdep. This does not enable another port or machine.

### For Humans — automatic host preparation only

The host through 8c52b18de89a drops the dp_prepare and dp_source_id
attributes and the PHY retry path. The old dp_lab, dp_auto_clock
and dp_auto_start switches no longer enable anything. Initial setup
leaves input events alone. A failed preparation consumes the attempt.
The driver still checks the activation and limits before HPD.

A local comparison used all 1,048,576 pairs of encoded rate, lane
and higher-rate fields from the two adapters, including reserved
encodings. The old automatic path and its replacement agreed on
every return code and limit with both GCC and Clang. Of the
synthetic pairs, 1,080 admitted HBR2 and 360 admitted HBR3.

The paired arm64 guest used display 3e40b256afa9 with KASAN and
lockdep. All 113 cases passed, as did a separate local run with 15
additional simulated ownership cases. With Apple DRM built in and
KUnit off, a 16 KiB kernel linked both with the USB4 host and PHY
built in and with them as modules. Only the built-in combination
includes the experimental preparation path. The new pair still
needs physical validation on an appropriate kernel.

### For Humans — one graph lookup for the host and display driver

Host 1cf543ad2385 and display 47da9112516d share the Apple connector
helper. It follows a point-to-point link in both directions. The host
checks the router and SuperSpeed connections. The transmitter checks
the display and SuperSpeed connections. Its named DP PHY must provide
the DP function of the same controller. The helper does not establish
that a clock sequence is safe on another port.

A local arm64 guest checked 112 synthetic descriptions and 30 paths
from ten saved Linux device trees. The saved display engines were
disabled. A further 21 cases modeled enabling the assigned engine
on an enabled route. Host selection, display mux lookup and listener
registration each matched the expected results for all 163 cases.
The test used dummy devices and never selected a physical mux.

### For Humans — generic path and adapter checks

Two small series on the maintainer's Thunderbolt base bfaa5a2ac960
are available separately. Each also applied unchanged to Linux 7.3.9.
The arm64 guest used KASAN, lockdep and simulated configuration
responses. The extra cases are local fixtures. Neither series needs
the Apple host driver or display driver.

* usb4/path-reuse at ace32b368440 limits rollback to entries touched
  by this attempt, waits for pending packets on a disabled hop and
  avoids a second read on an idle hop. Both bases passed the 45
  existing tests and 71 simulated checks. The respective baselines
  passed 28 of the 71 additional checks.
* usb4/dp-adapters at 45052a7797a4 checks setup failures, orders
  shutdown and requires a successful high HPD sample on discovery.
  Both bases passed 45 existing and 60 simulated tests with either
  version of the path code. Sixteen cases previously accepted an
  inherited tunnel after a failed status read. These cover two
  failure types across four adapter pairs and two allocation modes.

Host 4dad080f85ae with display e938fde78394 passed the paired guest's
113 tests. A failed HPD read can now tear down an inherited tunnel
during discovery. Neither discovery nor guest tests establish why
a retained display route lost its output after wake. No physical
machine ran these new revisions.
