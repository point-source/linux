# Native79 functional validation

Source `6ae2bb97444852cb21d4188f75df40d9043c5624` passed the tested T6041 front-left LG and downstream-dock path with global PCIe hotplug polling disabled. Three owned polling controllers appear with LG alone and four with the dock. Exact-source policy, exclusive host ownership and runtime behavior establish the fallback; private host bits were not directly traced. Mixed-host IRQ behavior remains unqualified.

The matching verifier passed kernel notes/files, rollback, stock GRUB default, both restored Linux boot bundles, seven Apple read-only guards, helper masks, empty overrides and saved profiles.

- Automatic activation exercised one guarded HBR3 four-lane HOST clock operation and valid native 384-byte EDID. Normal compositor selection completed 5120×2160 at 71.998 Hz, RGB10/PQ/BT.2020. Cached mode/HDR evidence and a visible monitor HDR badge agree.
- Normal dock authorization enumerated 17 functions with assigned BARs: 13 bridges, two USB controllers, Ethernet and the intentionally unbound FireWire function.
- An uninterrupted RTC wake slept 18.096 seconds. All 13 bridges stayed D0 while three configured endpoints entered D3hot and resumed D0 successfully. Both xHCI resume callbacks returned zero. All 17 endpoint-policy values stayed at their default one.
- The same pinned USB children completed standard 18-byte descriptor transactions with MSI progress before and after sleep. Ethernet independently passed three gateway requests, RX/TX and MSI progress without new packet errors. Resources and identities survived; no new PM/controller/disabled-IRQ errors appeared.
- Postwake removal/reinsertion passed automatic 17→7→17 enumeration, preserving LG base resources and HDR. Freshly discovered USB children and Ethernet again passed real data/MSI checks. No reset, rescan or endpoint PM override was used.

The owner woke the first scope before its RTC deadline. Its interrupted result remains intact; a separate fresh scope supplied the completed wake result. No success marker was fabricated.

Offline review decoded 2,047 images across dock arrival, wake, removal and reinsertion, with one missing startup payload and no corrupt images. Wake picture appeared 2.947 seconds after the normal display request, then remained visible for 13.614 seconds without a decoded blackout. Camera settings restored and traces closed normally without loss. Maximum decoded spacing was 36.1 ms; thin tearing and shorter interruptions remain unexcluded. This does not establish pixel accuracy or universal compatibility.

Next is other-port bring-up. Our current DT describes the DP input only on front-left; pinned [public Linux descriptions](https://github.com/aurora-silicon/linux/blob/36a7ff0eaa63d008ac1fbc4219ad7d928545ae84/arch/arm64/boot/dts/apple/t6041.dtsi#L445-L492) supply explicit input-0 resources/IRQs for the other two ports. A resource-only candidate will preserve current timing policy and all provider/lifetime guards, with physical qualification still required.

Native interrupts, efficient bridge D3, audio resources/routing and broader feature/hardware coverage remain open. Polling and bridge D0 have power costs. No PR or macOS modification occurred.
