# USB4 PCIe tunnel on T6041 (j614c): what the macOS traces show

These findings come from m1n1 hypervisor MMIO traces of macOS 26 doing Thunderbolt hotplug on this machine. No Apple binary was disassembled. The full tables are in the master Mac's `~/usb4-traces/hotplug-run18/ANALYSIS.md`, and the device tree and register snapshot are in `~/usb4-traces/state-run24/`.

Use this together with `README-target.md` and the DT patch `0001-arm64-dts-apple-t6041-Describe-the-USB4-PCIe-tunnels.patch`.

## Confirmed

- **CPU ECAM below the tunnel root port works.** With the tunnel up, plain CPU reads of config space at 0x1c50000000 reached the whole tree: the JHL8440 in the display, the dock's Alpine Ridge switch, and the dock's xHCI, FireWire and i210 functions. Absent devices returned 0xffffffff with no fault. macOS itself uses the apciec-piodma engine for these accesses, but Linux doesn't need it.
- **The tunnel only comes up after login in macOS**, even with "Allow accessories" set to Always. It comes up after the CM activates the PCIe path from the host to the first router.
- **macOS brings the port up after the CM has activated the PCIe path.** The link is up on the first INTSTAT read after LTSSM starts. At ACIO wake the port has lost its state (APPCLK reads 0x100100), so macOS redoes the full init every time.
- **Unplug causes no writes to the apciec port block.**

## Differences from pcie-apple.c, most likely to matter first

1. **Timing.** macOS starts LTSSM only once the CM has activated the PCIe path, and redoes the whole port init after every ACIO power-up. Check whether Linux starts the link before `tb_tunnel_pci` exists. Also check whether the rescan path redoes the init when APPCLK bit 0 reads back clear.
2. **Interrupt registers.** macOS never writes PORT_LINKCMDSTS (0x210) or PORT_INTMSK (0x104). Instead it writes INTSTAT (W1C) and INTMSKCLR with 0x80a8d000. Linux writes ~0 to 0x210 and 0x104.
3. **Clock and reset order.** macOS does it in this order:
   1. Write PERST 0x814 = 1.
   2. Set APPCLK_EN, leaving CGDIS set.
   3. Poll 0x804.
   4. Write ltssm +0x20 |= 2, +0x1c = 4, +0x10 = 2, +0x14 = 1.
   5. Only then clear CGDIS.
4. **Writes Linux doesn't do:**
   - rc+0x74 = 0xffff
   - At ACIO power-on, apciec reg[5] (0x380020000) offsets +0x28/+0x2c/+0x30/+0x34/+0x58 = 0. This range isn't in the DT.
   - piodma[3] +0x14/+0x1c/+0x24: clear bit 15.
5. **Tunables.** Check that the values kboot copies produce the following:
   - debug+0x1000 &= ~1
   - fabric: clear bit 15 at 15 offsets
   - port: 0x140 |= 1, 0x2a0 = 0xa, 0x1090 &= ~1
   - config: 0x78 MRRS → 128, 0x718 &= ~0xc000, 0x814 = 0x2000f060
   - adapter acio0[4]+0x1008 = 6
6. **RID2SID.** After enumeration, macOS writes nonzero RID2SID entries at port +0x82c.. for devices below the root port (for example 0x80012e00 and 0x80022f00). Linux needs the equivalent for DMA from tunnelled devices.
7. **Windows.** macOS gives the root port a prefetchable window at PCI 0x4000_0000–0x7fff_ffff, below 4G. The DT patch maps the 64-bit window identity at PCI 0x8_0000_0000. Check this only once enumeration works.

## Test order on Linux

1. Boot with the DT patch and the kboot acio-parent change (see README-target.md), with the display and dock connected after boot.
2. Capture `dmesg` from both thunderbolt and pcie-apple, plus `lspci -tv`.
3. If the root port comes up but nothing enumerates below it, look at items 1–3 first.

## Also from the run25 trace (the full write-up is in the master Mac's `~/usb4-traces/replug-run25/ANALYSIS-run25.md`)

- **PDF:** CIO v2 has no PDF block. The T6041 ADT has no range at the T8132-style pdf address. macOS's only SOF/EOF write is RX ring options +0x14 = 0xffffffff, and it starts only ring 0. So making "pdf" optional in thunderbolt/apple.c is correct. macOS acks IRQ status 0xd0000 with 0x0fffffff, where Linux acks only BIT(idx).
- **RID2SID:** after enumeration, macOS writes one entry per DMA endpoint below the root port: index = SID = 1..n, value = BIT(31) | sid<<16 | rid. Bridges get no entry. Linux's bus-keyed SIDs (the DT maps buses 0-127) should also work.
- **DP tunnel (the 12 s teardown):**
  - The 12 s comes from `TB_DPRX_TIMEOUT` in tunnel.c.
  - macOS completes DPRX polling before it does any crossbar or PHY work.
  - In USB4 mode there is no lane switch. macOS only programs a DP PLL (atc-phy reg blocks [7]/[8]) plus a few enables.
  - macOS routes atc0's dpxbar to **DPIN0 (bit 0)**, not to the DP PHY (bit 8) that `apple_dpxbar_set_t602x` uses.
  - "Failed to get dp-phy: -517" is EPROBE_DEFER from `devm_phy_optional_get("dp-phy")` in dcp.c.
  - In macOS, DCPEXT0 drove atc0. The Linux DT ties dispext0 to HDMI and atc0 to dcpext1.
- **Unplug:** no register teardown, only power-gating. On replug, the full port init is redone from reset values.
