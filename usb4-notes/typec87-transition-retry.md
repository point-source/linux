# Retry rejected Type-C transitions

Audience: For LLMs. Assisted-By: LLM.

Source revision e26b424e8ba741c5b6846da8a26d661742ad2e52 fixes Linux
transition bookkeeping: rejected orientation, mux or router operations must not
be cached as successful, otherwise an unchanged later status can skip recovery.
The CD321x path now checks the sequence that quiesces the old route, sets the new
orientation, applies the mux and starts the router. It commits mode state after
acceptance and preserves reset/IRQ work through failures for ordinary status
handling to retry. The healthy direct-DP HPD path remains separate.

ACIO now returns EAGAIN after its existing stop when an invalid active target is
rejected, rather than reporting acceptance. No PHY timings, resource descriptions,
monitor exceptions, delay workaround or periodic retry timer are added. The seven
changed paths comprise three production/header files, two Kconfig entries and
two test files. This is an experimental combined change, not a PR.

One normal ARM64 build with fresh source/O and three serial QEMU guests passed
all102 exact individual KUnit records: DCP63, CD321x32 and ACIO7. All63 previous
DCP case names and pinned bodies remain unchanged. Normal PHY, DART, Rust,
16KiB pages and lock checking remain enabled; olddefconfig accepted only the
expected Type-C/ACIO dependency closure and offline label change. No skipped,
crashed, duplicate or missing cases, parser errors, or matched unexpected kernel
panic/warning/lockdep/log-loss lines occurred. Fifteen expected injected driver
error/guard diagnostics remain in the original logs.

The source manifest, image and configuration matched before/after the guests.
Actual host86 identity and all seven Apple read-only guards passed before/after;
protected repositories were unchanged, and owned children were verified absent
before returning the foreground cache lease. The ephemeral compiler workspace
was removed after saving the image, config, real offline counter/headers, logs and
receipts. No full cache archive was created. This standalone VM build did not
reserve or advance the native87 lab counter. Its image predates the Git label;
all seven tested overlay files exactly match the committed revision.

Offline result SHA256:
64589835f96cbdfd03f7d5b2b3d567fcdc94bea78fdb166cbe700b72e0f501cf.
Individual102-record verification SHA256:
0b0c96e67d4c549449e2b1aec8e22c458e04a9e9d6653fa334d12e155662fd71.

This does not establish a physical cross-port fix. The admitted83 failed case
already reached a new claim with old Linux ownership cleared, accepted source
rate/lanes, provider/clock and host HPD, but never reached active receiver
completion/EDID/mode. This change does not alter that downstream receiver path.
Native87 remains unbuilt/uninstalled, and86 remains the hardware control.
The next same-boot port trial separates early Type-C setup returns from that
later receiver-completion branch. No human review, DCO, physical conformance or
whole-history provenance certification is asserted. Existing provenance holds
and excluded sources remain excluded. No PR.
