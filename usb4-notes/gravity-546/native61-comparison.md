# For Humans — native 61 continuous status comparison

Native 60 verified one initial acknowledgment and one status notification,
but its private one-status-event cap leaves later requests untested. The
owned working reference contains two closely spaced input status events.
Do not interpret the remaining reset as evidence against all IRQ
maintenance until that limit is removed.

The new private 61 candidate uses the normal public status-IRQ path. Its
only functional difference from 60 is removal of the private ACK limit.
Clock words and placement, timing, color, service startup and runtime
unknown-event policy remain unchanged. Neither the separate AV transaction
proposal nor the callback-clock migration is included in this candidate.
The private initial-helper tracing attribute remains.

Source and cache audits, native Image/EFI/notes, all 4,938 signed ARM64
modules, dependencies and preserved allocated sections/BTF passed. The
board is byte-identical to 60. The protected initramfs retains the same
native SPI/SPI-HID/module set and exact storage guard rules. A checksum
wrapper accidentally renamed a hardware filename; its failure was
preserved, and corrected read-only finalization required no new link or
build-counter reset. Hardware identifiers and descriptors are unchanged.

The actual 61 Image passed diskless, networkless boot, the exact ten graph
filters and corrected typed-source attachment with five readiness lines,
exit zero and empty stderr. A new event format was corrected before any
hardware test so an input notification cannot hide the next ACK line.
Independent review checked current/retained rollback, one-shot ownership,
multiple/coalesced delivery and rejection of invalid sources or replies.

The candidate is installed with the distribution default and all retained
kernels unchanged. The next single new boot requires a fresh observed
monitor power-off, then warning and one matching selection/reboot. Early
restoration will restore both original Linux bundles and retire only its
entry. The post-boot recorder closes before an exact-source preflight and
fresh observer can turn the paired monitor on once.

Collect 22 seconds of input IRQs, acknowledgments, coalesced notifications,
source/service identities and RPC results with mode/HPD/swap state, USB4,
EDID and camera. No physical 61 result is claimed yet. Multiple ACKs may
coalesce into fewer notifications; empty, mismatched and failed delivery
must never count as end-to-end success. Initial acknowledgment remains
one-shot per activation. Optical pixels and HDR need independent proof.

Runtime HPD-level events are still incomplete. The private AV transaction
experiment and larger clock-ownership draft are saved separately, unbuilt
and untested. No pull request is open.
