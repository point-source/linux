# Gravity native75 PCIe restoration candidate

The downstream dock test found a concrete missing dependency in native74:
USB4 PCIe tunnels activate, but the board has no external PCIe host
description, so Linux cannot enumerate the dock's PCIe controllers.
The existing T6041 host description had already been tested on this board.

Native75 restores those exact three-port device-tree additions and the
separate reviewed reservation fix. It retains the validated display,
timing, source-loss and retained-link wake code unchanged. The original
DART register apertures are used; earlier temporary aperture, polling
and command-line reservation trials are not imported.

The reservation change passes the available bus budget into the
existing child scan on both Apple tunneled scans. It does not establish
adequate MMIO sizing or solve every hotplug event and stale-device case.
Those remain hardware validation items.

The native image, signed modules, unchanged observer ABI, initramfs,
source archive and reviewed device-tree additions passed their checks.
A scoped desktop automount suppression rule covers storage behind the
experimental PCIe hosts. Existing kernels and the Linux boot bundles
remain rollback-protected. Hardware boot and dock validation are pending.

The focused shutdown fixture also passed all45 ARM64 KUnit cases and
seven parity matrices with26946 comparisons. Replacing only the fixed
dispatcher with the previous version makes the new shutdown test fail
at the expected suspended-provider path. The fixture is still a review
patch, not part of the native75 source.

The independent Mutter draft builds with the native backend and warnings
as errors. Three existing pure utility tests pass in device/session-free
isolation, and Clang reports no new diagnostic versus pristine50.7.
These checks do not validate actual connector recovery; the installed
compositor is unchanged.

Next: boot once, verify the new hosts, restore direct72Hz video and HDR,
then test normal parent-first dock authorization, enumeration and
removal with simultaneous display observation. Monitor and dock now
have independently controlled power, enabling unattended iterations.
No PR has been opened.
