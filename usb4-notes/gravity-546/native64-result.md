# Corrected EARLY-clock control64

The private control now preserves the existing driver's bounded stateless
callback replies. The callback that stopped control63 returns successfully,
and the original, current tunnel claim reaches the accepted zero-lane
request. This fixes the control's compatibility regression; it does not
resolve the external display failure.

The physical clock routine runs exactly once, after ARM and the initial
acknowledgment, inside source preparation. It returns zero in 625 us and
publishes the expected source/provider readiness. Three later zero-lane
callbacks return successfully without repeating that physical operation.
All 45 observed callbacks retain their captured current claim. Three normal
runtime IRQ acknowledgments and notifications also complete successfully
with matching source, claim and service ownership.

The first mode remains 5120x2160 at 72 Hz, 10-bit RGB SDR, with the same pixel
timing and saved profiles as the prior controls. Its first AV interface
termination occurs 1.346 seconds after mode selection, versus approximately
1.340 seconds in controls61 and62. The original failure therefore persists.
The early observer intentionally reports its separate deferred-semantics
field false; the positive result is that this EARLY control was exercised.
It is not evidence that deferred timing works or fails.

Both bounded recordings completed with zero per-CPU loss counters. Typed
tracing and preflight stderr are empty. A valid 384-byte native EDID was
captured; direct USB4 remained 20 Gb/s on two lanes in each direction.
The current internal display remains active, while external scanout is
inactive with a bad link state. These facts do not claim sustained external
video, HDR, optical-pattern success or working PCIe devices. Private camera
captures are retained separately and are never published.

The next comparison uses exactly this corrected implementation and changes
only the existing clock-phase boot flag. Build identity and attempt names
will be new. Timing, color, profiles, PHY policy and normal IRQ handling stay
fixed. The prior 208-case ARM64 KASAN/lockchecking proof is reusable only
with exact unchanged functional source; the actual new Image and its probe
ABI still need independent VM and native packaging checks.

The seven Apple read-only guards, original Linux boot bundles, installed
files, rollback kernels, stock default, helper masks and parameters were
verified after this boot. No test or reboot was replayed. The control is
consumed; no production-ready or generic native-route support is claimed.
No PR is open.
