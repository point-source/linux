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
