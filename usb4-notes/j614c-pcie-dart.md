# For Humans — j614c front-left PCIe DART trial

The LG remained connected directly to the front-left USB4 port during
a restart of lab build 26. The downstream dock and physical HDMI port
were empty. The only change to the active device tree was an increase
in the PCIe DART register range from 16 KiB to 128 KiB.

## Boot and display baseline

* The live device tree and Linux resource map both showed the 128 KiB
  region at 0x38c000000. It ends immediately before the first PCIe port
  resource. The DART initialized with 256 streams. The original Linux
  boot bundle was restored on disk and compared byte for byte with
  the backup while the running kernel retained the trial range.
* The PCIe host initially reported no link. Both tunnel paths activated
  and the link came up at 10.35 seconds. The root port and six switch
  ports enumerated. The LG downstream bridge was empty in D3hot with
  automatic runtime power management.
* USB4 ran two 20 Gb/s lanes in each direction. All 28 receiver read
  timeouts preceded the single HPD assertion. The first external modeset
  at 14.29 seconds was 5120×2160, 71.998 Hz, 10-bit RGB PQ without DSC.
  No further modeset or external power cycle occurred through login.
* All 60 one-second samples showed HBR3 ×4, averaging 12.13 million
  video packets per second. The camera confirmed both color bar orders
  and the desktop return after login. PCIe root error counters, DART
  fault interrupts and unhandled interrupt counts stayed at zero.

The wider range includes the stream exception bitmap at offset 0x4000.
The driver also checks the hardware revision before using that path.
The mapping and zero interrupt count alone cannot prove that the path
was selected or that it handles a dock removal correctly.
