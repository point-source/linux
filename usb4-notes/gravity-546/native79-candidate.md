# Native79: host-scoped hotplug polling candidate

Candidate `6ae2bb97444852cb21d4188f75df40d9043c5624` is a direct child of
validated #78. The full USER build passed 4,938 signed modules, exact native EFI/
Image/notes, unchanged device tree, sixteen observer ABIs and full source checks.
The separate protected initramfs, nine artifacts and private cache also pass. No physical #79 boot is claimed.

[The reviewed five-file patch](patches/native79-host-hotplug-poll.patch) adds
a generic host opt-in for existing PCIe hotplug polling. Controllers snapshot
global-or-host policy once, then use it consistently for notifications, command
waits, request dispatch and matching thread/IRQ allocation and teardown. Apple
tunneled hosts opt in through their existing hardware descriptor. Other hosts
retain the normal IRQ path. No monitor/dock identity, BDF, retry or delay is added.
The private configuration only changes its build label.

The interval is clamped locally rather than written back to the shared parameter.
Valid/default timing, including the existing first-poll delay, remains. Invalid
parameter readback differs. Bridge-D0 policy and normal endpoint PM are retained.
Application to exact78, resulting blob hashes and whitespace checks pass. The
host-structure layout change required a full rebuild.

The new one-shot entry must omit global force-poll mode. Qualify global polling disabled plus
actual opted-in host/controller polling, hotplug, real USB/Ethernet data, HDR and
one full-hierarchy wake. Mixed IRQ/polling hosts and other Apple machines remain
untested. Native IRQ delivery and bridge D3 remain unresolved; no battery saving
or universal compatibility is claimed. No PR or macOS changes.

The checked candidate is now installed and selected for one new boot. Stock
default and immediate78 rollback remain available. The normal observed preboot
dock/display power-off sequence closed with camera restoration and zero trace
loss. Automatic restoration and one fresh attachment observer are prepared;
owner sign-in follows the reboot. No physical79 validation is claimed.
