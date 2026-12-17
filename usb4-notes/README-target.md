# T6041 USB4 PCIe tunnel test (for the session on the target's Gravity Linux)

Goal: check whether PCIe devices behind the OWC dock enumerate on the
j614c once the device tree describes the USB4 PCIe tunnels.

## What's here

- `0001-arm64-dts-apple-t6041-Describe-the-USB4-PCIe-tunnels.patch`
  Adds a PCIe tunnel and its DART under each T6041 ACIO
  (`usb4_{0,1,2}_pcie`), modelled field-for-field on the T8132 nodes.
  All values come from this Mac's own ADT. The patch is against
  `integration/apple-silicon-7.3-20261213-544` (the 544 kernel) and
  compiles for t6041-j614c, t6041-j616c, t6040-j614s and t6040-j616s.
  Untested on hardware.

## Build (in ~/src/linux-544, using the same recipe as thunderbolt-notes.md)

The kernel needs all three of these together:

1. The PDF patch (deaa223ab on point-source/linux
   thunderbolt/t6041-optional-pdf). It's already in the tbpdf builds.
2. This DT patch: `patch -p1 < 0001-arm64-dts-apple-t6041-Describe-the-USB4-PCIe-tunnels.patch`
   (or `git am` if the tree is a git checkout).
3. `CONFIG_PCI_DYNAMIC_OF_NODES=n`, because with it on, devices behind a TB dock
   lose INTx (`of_irq_parse_pci: failed with rc=-22`); see GravityLinux/packages#1:
   `scripts/config -d PCI_DYNAMIC_OF_NODES && make olddefconfig`

Also check `CONFIG_PCIE_APPLE` is enabled (it drives the internal Wi-Fi and SD
controller, so it should be).

## Before rebooting

Never boot a kernel built from the public branch on this j614c (the keyboard
and trackpad die). Use the 544 tree only.

Check that the installed DTB has the tunnels:

    scripts/dtc/dtc -I dtb -O dts /boot/dtb-<ver>/apple/t6041-j614c.dtb 2>/dev/null | grep -E "pcie@1c[567]0000000|usb4_[012]_pcie ="

Expect three `pcie@1c…` nodes and three aliases.

## Test

1. Boot the new kernel and plug the OWC dock (with or without the LG
   monitor) into a LEFT port.
2. Collect:

       dmesg | grep -iE "pcie|apple-pcie|tunnel|thunderbolt|dart|of_irq" > tb-pcie-dmesg.txt
       lspci -tvnn > tb-pcie-lspci.txt
       ls -l /sys/bus/thunderbolt/devices/ > tb-pcie-sysfs.txt
       ls /proc/device-tree/soc/cio@381ac0000/pcie@1c50000000/ | grep tunable

   The last line shows whether the bootloader copied the bridge tunables
   (`apple,tunable-rc`, `-fabric`, `-debug`, `-pcie-adapter`). If it's empty,
   the Gravity stub's m1n1 is too old, and we chainload ours instead.
3. Hot-unplug and replug the dock once, then collect the same again.

What success looks like: a `pci 0001:00:00.0` (domain 1 = port 0, 2 = port 1,
3 = port 2) root port, then the dock's PCIe controllers (the OWC dock's USB and
Ethernet controllers sit behind its PCIe tunnel) in `lspci`.

Send back the three files and anything odd in full `dmesg`.
