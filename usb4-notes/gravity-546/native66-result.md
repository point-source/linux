# Host clock boundary result66

The intended host-owned boundary is exercised. Source preparation performs
ARM and the initial acknowledgment without CLOCK. Display setup returns
successfully; the original connection then runs the physical clock once,
publishes readiness and asserts HPD. Three later accepted zero-lane requests
use the idempotent ensure. All 45 captured callbacks remain current and
return successfully. Four normal IRQ acknowledgments and notifications also
return successfully with matching source, service and claim ownership.

The matched first 5120x2160 at 72 Hz, 10-bit RGB SDR mode still terminates
1.342908 seconds after selection, versus 1.345704 seconds in control64.
Moving CLOCK to this boundary therefore does not resolve the first failure.
No host HPD withdrawal or source loss precedes that termination. A completed
first framebuffer transaction does not prove visible pixels or identify the
firmware's reason for ending the interface.

After republication, the bounded capture shows EDID and HPD restored but no
second modeset or external swap; bad link state persists. A much later long
display-off/wake episode causes another preparation failure. The later
inactive/no-EDID snapshot must not be presented as the immediate first-reset
state. There was no recorded host suspend.

Both bounded traces complete without loss and typed stderr is empty. Native
EDID checksums and USB4 topology are healthy; all seven Apple guards, original
Linux bundles, installed files, rollback and stock-default checks pass.
Camera frames decode, but no changing-pattern, sustained-video or HDR success
is claimed. Raw evidence and camera scenes remain private.

The strongest next comparison is one fresh warm attachment on unchanged66.
The older working56 capture was warm, so client/session context and the
entire mode/color sequence must be recorded rather than treating it as a
matched cold control. Any ordinary recovery commit or optical stimulus will
use a separate planned scope. No repeated66 boot or live clock rescue follows
from this result. No production-ready support or PR is claimed.
