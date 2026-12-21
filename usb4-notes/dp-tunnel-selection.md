# For Humans — DisplayPort tunnel selection on CIO4

The goal is to drive a display according to its advertised modes and
the path's capacity, regardless of the monitor model or intermediate
Thunderbolt devices. This branch is a lab experiment.

## Baseline on build 27

An OWC Thunderbolt 3 dock and a Dell U4021QW both negotiated two lanes
of 20 Gb/s in each direction. PCIe authorization was held for the test.
Only the PCIe root was present. The connection manager activated the video
and both AUX paths from DP IN 0 to the second router's DP OUT. Both
adapters advertised HBR3 x4. The connection manager reported 36,000 Mb/s
available each way. Receiver reads timed out with the display controller
still disconnected. This established transport discovery only.

## Changes to test

* Resolve the DP OUT adapter from the connection manager's tunnel for
  the wired DP IN. Check the whole path under the domain lock. The
  activating state matters because training depends on the source clock.
  Keep the powered-domain checks and reject clock rates the lab has no
  programming sequence for.
* Remove the unconditional downstream adapter control write from the lab
  clock sequence. A setting observed on one display needs independent
  evidence before it can be used on another adapter.
* When USB3 allocation is estimated in software, preserve its full
  estimate and limit only the additional PCIe weight when HBR3 x4 fits.
  Calculate this at each link. Explicit PCIe and existing DP reservations
  still count. This does not guarantee quality of service under load.

The opt-in controls on this branch are thunderbolt.apple_dp and
dp_prepare. The older LG service does not drive this interface.
The hardware guards still limit the clock experiment to the front-left
j614c controller and four lanes at HBR2 or HBR3. The USB4 first-hop
timing configuration and the change to the adapter control write both
need hardware regression tests. Existing LG-only EDID and HDR helpers
are historical tools. They must not supply capabilities for other sinks.

## Offline validation

The bandwidth patch alone passed all 46 Thunderbolt KUnit tests on
three arm64 QEMU configurations. A separate test harness using the
lab lookup function passed 47/47 on each, including a direct display,
a different output behind a dock, an unplugged intermediate router,
an inactive tunnel, a missing tunnel and the wrong input. These tests
do not emulate the Apple PHY or measure physical video.

## First docked video with the lab clock on build 27

A temporary tool located the active output from the connection manager's
route and checked both DP adapters, the hardware power state and the rate.
PCIe was kept inactive. This test used the running kernel's lab display
controls and a guarded clock sequence. It did not run the new kernel
lookup or exercise the software USB3 estimate.

The receiver capability read completed about 26 ms after HPD assertion.
The controller selected 5120×2160 at 29.995 Hz with 10-bit RGB SDR, no DSC.
A camera confirmed that the two sides of a color pattern changed places.
The operator saw brief thin black horizontal lines. This was a picture
with visible defects.

The preferred real timing from the controller was 5120×2160 at 59.985 Hz.
Ten-bit RGB at its 703.75 MHz pixel clock requires about 21.11 Gb/s before
additional overhead. The tunnel reported HBR3 ×4 and 25.92 Gb/s consumed.
Both hops stayed bonded, with zero PCIe root errors and DART fault
interrupts over 90 one-second samples. The display ingress counter advanced
at about 10.24 million packets/s. Two camera tests failed to show the
expected pattern reversal. Returning to 30 Hz caused three stream
terminations before the camera verified the picture again.

Disabling the host's low-rate time packet source while both downstream
links used bidirectional high-precision timing did not by itself recover
the 60 Hz picture. Neither packet counts nor a successful modeset are
sufficient to declare a display test successful.

During a subsequent live restart of time synchronization on the first
hop, the Apple Thunderbolt coprocessor reported an assertion. The
restore writes were attempted, but readback timed out. Further
configuration reads also timed out, including at the host. Testing
stopped before any change to the second hop. Do not repeat this
sequence on a live link.

Unplugging the upstream cable removed both routers, the Thunderbolt
domain and the PCIe root. The coprocessor failed to acknowledge shutdown.
Linux continued teardown and all four controller and five PHY power
domain clients reported suspended.

The display controller still reported an active connector after unplug.
Lowering HPD released the display route. The original display settings
and automatic authorization policy were restored without a reboot.
A fresh attachment is still needed to verify controller startup.

These observations do not isolate a cause of the display artifacts or
establish that the bandwidth accounting change affected the test.
