# Native74: retained shutdown budget and blanked recovery

For Humans.

The corrected73 wake experiment identified the first failed request:
the external HDR checker rejects a full re-enable because both active
and idle link pairs are empty after suspend. Current timing, EDID and
HDR generations remain valid. This blocks the combined atomic request
before either display powers on; normal display-only blanking passes.

The candidate changes two driver files. An owned, ordered zero-lane
shutdown with a valid pending idle pair no longer asks the suspended
connection manager to prepare a clock. Initial zero-lane preparation,
nonzero settings, final owner rechecks and actual trained-link
confirmation remain required. An idle pair proposes a future mode; it
never authorizes scanout. The DRM suspend snapshot also retains validated
tunnel claims independently of whether the desktop already blanked a CRTC,
so the existing same-claim resume reprobe is reachable.

One native build completed. Exact source checks before and after build,
EFI/Image/notes, module package, unchanged board, observer ABI, protected
initramfs, retained rollback and private artifact checks passed. A fresh
traced shutdown of73 returns withdrawal0 in10.234ms, with panel active and
no remaining USB4 devices. Original Linux bundles, saved stock default
and all seven Apple read-only guards are retained by the boot transaction.

Hardware validation of74 is still pending. Existing unit fixtures that
seed an idle shutdown but expect clock preparation need targeted updates;
this preparation does not claim those suites passed. The immediate trial
is normal attachment followed by one corrected RTC-assisted sleep, tracing
setting reply codes, idle-budget retention, recovery claim, actual active
link and first successful HDR modeset. No transport relabeling, GOOD reset,
maximum-budget fallback or display-model exception is included.

[Source review diff](patches/native74-idle-shutdown.patch) applies with
git apply --unidiff-zero to its matching private73 base. This is a lab
review artifact, not a complete upstream series. Signing keys, build caches,
raw logs and scene images remain private. No PR has been opened.
