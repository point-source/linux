# For Humans: native78 bridge power policy candidate

Native77 loses both dock USB controllers after real sleep. Configuration is
inaccessible during noirq restore, and complete late driver initialization
still fails. Retaining the eight occupied-path bridges in D0 makes both
controllers resume and complete actual USB transactions, while three configured
endpoints still use D3hot. Ethernet, resources and LG video recover. PCI restore
now succeeds before NHI restart, so this result needs no NHI phase change.

Source 1e91aeda10e032eb28a871d690009b309a06bf30 extends the existing host runtime
policy into a bridge-D3 capability limitation. Four code files change, with
private lab label/config changes separately. The immutable capability is set
before enumeration. Normal PCI PM retains hierarchy bridges in D0 using existing
skip_bus_pm propagation; endpoint callbacks/power states remain normal. Other
hosts keep their default-zero policy. No sink/dock identity, BDF, delay or retry
is added.

The opt-in is the existing Apple tunneled-host descriptor. Qualification outside
tested T6041 remains open. The policy covers every hierarchy bridge, including
unused branches that the four-leaf comparison did not retain. The candidate
needs a native boot and full-hierarchy sleep/data validation before a working
kernel claim.

This conservative policy has a power cost. Native bridge D3 recovery remains
future work. DT, DisplayPort/clock code, HBR3 budget, saved profiles and polling
parameters are unchanged. Per-host polling remains a separate draft. Candidate78
has passed the native build, 4,938 signed-module checks, all 16 probe ABI checks,
byte-identical77 DT, exact source archive and protected 1,316-module initramfs
checks. It is installed and selected for one first boot. Stock default and77
rollback remain intact; all seven Apple read-only guards pass. It has not booted,
so full-hierarchy native validation remains pending.

The adjacent zero-context patch reviews four code paths against native77 source
b3d20feffdcb2c645a94de1fe5bdcc8253bfbe0b and omits private build labels. Use
--unidiff-zero only against the matching foundation after review. Native source,
image/module/BTF/ABI/initramfs and rollback checks remain required. Original
failure receipts stay private and intact. No PR or production-readiness claim.

The owner will power down and move to the Dell configuration before the first
boot. Automatic LG bench dispatch is held while original boot-file restoration
and passive startup recording remain enabled. Next validation uses actual Dell
ownership and capabilities; the LG/dock full-hierarchy test waits for its return.
