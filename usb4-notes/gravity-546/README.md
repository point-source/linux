# For Humans — USB4 DisplayPort on Gravity 546

This experimental integration series starts at Gravity 7c954ab42ec3.
The 160 USB, 170 ATC, 260 SPMI Type-C and 270 Thunderbolt topics in
its history match the maintainer's four WIP source trees. The ATC
commits have different IDs and identical trees. The Thunderbolt
sources match the 270 topic at bfaa5a2ac960.
The display sources start with the 200 topic at b60601d094ba, including
its vblank timer. The fork has separate topics for USB4 path lifetime
(`usb4/path-reuse`), adapter discovery (`usb4/dp-adapters`), Apple DRM
scanout (`usb4/dcp-scanout`) and power handling (`usb4/dcp-power`).
The two display topics share the event fix in `usb4/dcp-vblank`.
This integration includes those changes.

## How the pieces fit

1. The USB4 connection manager admits the path and checks both adapters.
   It publishes a source with a connector, input and activation ID.
   Receiver negotiation can run concurrently with source preparation.
   An offer is still tentative until the driver has verified it.
2. ACIO owns the optional DP input clock resource. The PHY driver checks
   both graph links and the powered USB4 state. The Apple driver supports
   the first DP input on a single T6041 route behind a default-off opt-in.
   When enabled, it excludes the unclocked second input before pairing
   a new tunnel. Sources on a dock or another device router retain
   priority. Extending support needs verified wiring and clock controls.
3. The display crossbar reserves the stream across physical and tunneled
   outputs. DRM validates the native PHY, claims an available transmitter,
   watches the source and rechecks it before HPD. A replacement can wait
   while the previous CRTC releases the stream.
4. Firmware link limits and the accepted link are tracked separately.
   The mode chooser accounts for the actual link, clock margin and line
   padding. The uncompressed path supports RBR through HBR3 and 1, 2 or
   4 lanes. It excludes compression and 4:2:0-only timings. HDR is an
   experimental opt-in for a restricted RGB10 PQ preset.
5. The display driver invalidates stale EDID and timing data on route
   changes, tracks completed swaps by ID and holds scanout per surface.
   It can drop an unusable external mode from a saved atomic state
   while restoring the panel. After a modeset it checks that the
   requested timing and color still exist and fit the accepted link.
6. A completed link change can invalidate a running stream. DRM marks
   the assigned link bad and requests a new mode. A probe that ran
   too soon gets another chance when a filtered mode fits. On resume,
   a retained output whose saved mode was dropped gets a fresh probe
   even if the hotplug level never changed.
7. A display controller may report a connection before the activation
   command fails. After a confirmed withdrawal, disconnect the old
   display and discard its modes even if HPD was never asserted.
   Keep the route until the old scanout stops. If withdrawal fails,
   keep ownership to avoid driving the same hardware twice.

## Reproduce the guest run

Use a native arm64 Linux build host with a full local copy of this
branch. The script uses Bash, awk, Git, GNU Make and binutils, Clang, the
kernel Rust and bindgen prerequisites, GNU tar, GNU coreutils and QEMU
for AArch64. Tested with Clang 22, Rust 1.100 and QEMU 10.2. Reserve
about 5 GiB of scratch space for the source, objects and logs.

From the repository root as an ordinary user, run

```sh
bash usb4-notes/gravity-546/test-guest.sh
```

The script exports the tree at commit 32386735526b to a fresh directory
and keeps the directory for inspection. The command prints its location.
`JOBS` controls parallelism and `TMPDIR` chooses scratch storage. The
guest has no disks, network or device passthrough. It uses KASAN and
lockdep. The default page size is 4 KiB. Set `GUEST_PAGE_KB=16` to
repeat the test with 16 KiB pages. The tool checks individual cases,
all eight suite summaries and a clean guest exit. It leaves the host boot
configuration untouched.

| Suite | Cases | Main coverage |
| --- | ---: | --- |
| Thunderbolt | 60 | Input and output selection, routes, budgets, grants and offers |
| Apple display crossbar | 4 | Stream contention, rollback and provider lifetime |
| DCP auxiliary services | 3 | Controller layout and channel reuse |
| DCP scanout | 9 | Layer replacement and buffer retirement |
| DCP vblank | 14 | Event ownership, late callbacks and skipped frames |
| DCP Type-C | 2 | Lane assignment and shared engines |
| DCP color | 6 | Payload choice, link encodings and HDR metadata |
| DCP resume | 60 | Restore, retraining, probing, swap start and teardown |

All 158 cases passed in clean 4 KiB and 16 KiB builds. The frame
rejection fix also passed a separate 84-case guest fixture covering
seven controller profiles and both flush paths, with and without an
older frame pending. The subsequent allocation failure fix passed
76 additional synthetic adapter cases, the unchanged 158 cases on
16 KiB pages, and a Gravity-configured driver build. These temporary
fixtures are described in the [wake notes](wake.md). Two further
4 KiB builds each passed 98 cases. One disabled system sleep and
the other disabled USB4. Both kept runtime power management enabled.
The 16 KiB configurations
linked with Apple DRM built in and USB4 either built in or modular.
GCC also compiled the changed drivers and board tree with a Gravity
546 configuration adapted by olddefconfig. The board emitted the same
18 device tree warnings at W=1 as the original 546 source. The three
Thunderbolt test stack warnings in the KASAN builds also occur in
the original tests.

Building Apple DRM as a module failed at modpost on both the original
546 revision and the integration tree. Both builds lacked the same
four arm64 direct-map and cache symbols. Use built-in Apple DRM for
these tests.

The [implementation roadmap](roadmap.md) separates source reconciliation,
first link preparation, recovery, startup and the broader feature scope.

## Hardware evidence and remaining work

A previous, private Linux build drove a direct 5120 × 2160 display at
71.998 Hz with a native three-block EDID, four HBR3 lanes and uncompressed
10-bit RGB PQ. One observed system wake lost the remote DP output and
recovered the desktop by replacing the source and display claim on the
same router. The final mode request came about 6.74 s after router
thaw. On a later wake outside the temporary offer window, a new source
appeared without a display claim. That build used a different offer
policy and receiver timeout. The cause of the initial link failure
remains unknown. See the [wake comparison](wake.md)
for the initial link failure, the recovery path and remaining tests.

This tree has only run in virtual machines. Physical validation still
needs the platform binding and clock sequence reviewed, working native
inputs, repeated reconnects, wake and bandwidth changes on direct and
docked displays. Floating transmitters need a compatible claim and release
path. Short dropouts on an independent display remain unexplained.
Check color output on the sink before treating a software state as proof
of HDR accuracy. The results do not establish USB4 or DP conformance.
