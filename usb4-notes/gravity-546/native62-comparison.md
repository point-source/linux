# Bounded AV startup comparison

The continuous native #61 experiment delivered three source-owned HPD requests
through the normal driver and received three successful firmware RPC results.
An additional request completed while the proposed mode was valid, before
the first AV termination. That termination still followed mode selection by
about 1.34 seconds. Servicing these requests therefore did not cure the first
reset. A later unsupported level event is a separate incomplete path.

The next private comparison adds only a transaction observed in an owned
working reference: video service group 0 command 22, a 48-byte payload containing
the scalar 2 at byte 32. Its meaning is unknown. Another working Linux run
lacked this transaction, so it is not established as a universal requirement.
Clocks, rate, color, properties retrieval and the normal IRQ path stay fixed.

The candidate runs after successful framebuffer power-on, with retained
source/claim, DCP lifetime, publication and service checks. A guarded compact
transport keeps the publication current through atomic pending registration
and one-fragment ring commit. Allocation, mutex acquisition, ring-space
waiting and reply waiting occur outside publication/service spinlocks. A
stale publication prevents transmission. A single reservation per DCP boot
prevents replay on service republication; it does not supply a general wire
epoch or solve all service-identity reuse.

Independent review found and closed a pre-transmit publication race. The
reviewed implementation passed 181 cases in 10 suites in a diskless ARM64
16 KiB guest with KASAN and lock checking. Six new cases exercise the actual
pending/ring/receive boundary, including retirement during setup or ring
backpressure, current-owner commit and ordinary teardown/reply progress.
Higher-level cases also cover the exact payload, once-only/error behavior,
post-call ownership and power/layout exclusions. These are software proofs,
not native display or protocol-conformance results.

The native observer will distinguish transport return, actual received
payload length, source/publication ownership, unsolicited reports, lifetime
and optical evidence. A reply alone is not activation, video, HDR or a
production fix. No transaction is an unexercised hypothesis; a valid reply
with the same reset rejects sufficiency of this scalar alone. Reports are
read-only evidence; no new report acknowledgment or forwarding is added.

The native build has completed. Its EFI payload and 112-byte notes match
its Image; all 4,938 signed modules pass exact release, dependency and
preserved allocated-section/BTF checks. The board is byte-identical to #61.
The candidate-only initramfs contains the same 1,316 module set, native
SPI/SPI-HID and unchanged Apple protection rules. All four maintainer WIP
heads were checked again and match the previously integrated revisions.

The exact #62 Image also passed a diskless, networkless VM preflight:
all ten boot graph filters, fourteen required observer symbols, five
readiness lines, no tracing stderr and exit zero. The observer uses a
bounded ARM64 entry/return probe for the unchanged nine-argument properties
API, which the pinned tool cannot observe with typed probes; the new
eight-argument guarded API remains typed. Reports are decoded with their
descriptor-free service header and checked actual body length. No host
probe or hardware action was used for this VM proof.

The audited native source/object cache is saved and integrity-checked. It
contains a local signing key and remains private.

The candidate is installed and selected for one new boot. The distribution
kernel stays the default; current and retained rollback images/modules,
all seven Apple read-only guards and both original Linux bundle backups
were verified. A fresh passive observer traced before the sole monitor
power-off, then verified USB4 detachment, the active internal panel and
zero trace drops. The next action is the single warned reboot. Early
restoration will restore both original Linux bundles and retire only the
matching entry; the automatic observer must pass its new-boot preflight
before turning the monitor on once. No physical #62 result is claimed.

The separate clock proposal passed 183 software cases after two ownership
races were reproduced and fixed. A separately preserved failing fixture
still demonstrates late callbacks reaching a generic PHY without a native
route owner. That policy gap, additional domain-lookup race coverage and
physical callback reachability block native clearance for the clock draft.
It is not included in #62. No PR is opened.
