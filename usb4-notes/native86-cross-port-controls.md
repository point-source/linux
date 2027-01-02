# Native86 same-boot all-port controls

Audience: For LLMs. Assisted-By: LLM.

The same86 kernel has now driven the LG through all three ports in one boot,
sequentially, including rear-left to front-left to right transitions.
A newly traced rear release cleared source1/claim1 ownership. The LG remained
powered off during a real cable move under a fresh owned trace. After clean
closure, a new front-left startup observed the expected USB4 host, source2,
claim2 and DCP1, then active receiver completion, native EDID,72Hz output and
visible picture. There was no intervening reboot or new driver installation.
This qualifies this direction and control, not a general cross-port repair.

A first front preparation stopped before camera startup and before any relay
because the coordinator omitted the required camera path in its authority record.
That failed capture remains preserved. A distinct fresh scope bound the actual
camera path and performed one normal ON. No failed scope or power attempt was
replayed; the reviewed driver and capture actor were unchanged.

The successful front capture accepted8100Mb/s x4 at the source and successful
DPTX wire-rate30 and lane4 setters. The early cached LINK30/0 preceded the lane
setter and is not interpreted as final negotiation. DP_COMPLETION state2 occurred
for source2. First/final DCP mode was5120x2160 at71.99767Hz, RGB10, PQ/BT.2020;
the native384-byte EDID had three valid checksums. Actual camera frames420,480
and600 showed wallpaper. An HDR badge was not established in the selected frames,
so software PQ metadata and optical HDR confirmation remain distinct.

The camera recorded702 buffers,11 empty; all691 nonempty frames decoded. All84
state samples kept the internal display unchanged, with55 active external
samples. The configured graph contained all16 optional names, including the12
normal Type-C/ACIO functions. All12 were invoked; outer int API results were0.
Two nested phy_set_mode_ext EINVAL returns, normal TMU/async/receiver-wait negative
returns and a PCIe link-not-up message remain in the evidence. Final PCI topology
had six functions. This is not a clean PCIe/dock or error-free-kernel claim.
All reported trace loss was zero and owned typed/camera/journal children closed0.
There was no observed native contention or unpublished-reservation cancellation.

A subsequent fresh front release also passed: a post-READY source2/claim2/DCP1
frame sequence146/swap150, exactly one successful display-release span
(1,415,661ns), then stored success, route release and owner clear with watermark2.
All192 loss values were0; internal video stayed active and the final OFF state
had no remote USB4 router and five PCI functions. Release qualification compares
the actual current mode and owner; an optical HDR badge is not a prerequisite.

| Actual evidence | SHA256 |
| --- | --- |
| Traced rear-to-front move |6cb0bfa2475fa3dbb85b77f9c6c9caa48e49e4c6181aeeb859d893b241388ee1|
| Independent move review |daadf5d285a1d31bea79587e5e9f3b5c197afef592f69e92e8a5871b4a9de598|
| Accepted front startup |8e6743db7f0d3651a4e675475fff72a55e141eb8b96f8f2255ed1172240bbeeb|
| Independent front startup review |574727c9d498d6852c102ebbf81353930db030e55cb586fe2036366bf06e8363|
| Qualified front release |4a5bed458d1d2772c21deae376cf8055efda051efadf3ecfaf836f4f0e865ec1|

The follow-up right-port test also completed. With the LG off, a newly owned
trace covered the camera connection moving from right to rear-left and the LG
cable moving from front-left to right. A real moved reply arrived60.903s after
READY. Two subsequent samples verified the unique0894 camera on the rear USB
controller, stable five-function PCI topology, no remote USB4 and internal video.
The move capture closed cleanly with zero reported loss before the next ON.

One new right startup observed host391f, source3/claim3/DCP1 and active receiver
completion. First/final mode was the same5120x2160@71.99767Hz RGB10 PQ/BT.2020,
with accepted8100x4/source setters, native384-byte EDID/allchecksums and visible
picture in original frames420/600. All84 samples preserved the internal display;
54 showed active external output. Camera705 buffers were contiguous, two empty;
all703 nonempty frames decoded. All16 optional graph names were configured;
negative nested PHY/TMU/async/wait results and PCIe warnings remain recorded.
Owned typed/camera/journal children closed0, with zero reported trace loss.
The camera remained independent of the display on rear-left.

| Right-port evidence | SHA256 |
| --- | --- |
| Traced camera/cable move |ffa83d8ea6af1b9d19a2c8aeaefa459f3af62ac081c009a509be96fa2f43e18f|
| Independent move review |6e87d5bc3d96ff4152877731e8585a66719c93cb9debaaa4de31de6de3458ef7|
| Accepted right startup |79e1029d03930798d94f1db2828fce56ae18c040ddb18df915858bf5bc183811|
| Independent right startup review |d247729f848fe2a751a8086e6c9807efe7991419702efab9b184aaf224ad56f6|

This establishes one-display functional routing through every port on this86
boot, plus the two captured port transitions. It does not establish simultaneous
multi-display operation, every transition direction, a repair cause for the old83
receiver failure, native/tunnel/native handback, or broad monitor/dock compatibility.
No hardware native-contention/cancellation callback was observed.

Software PQ is selected both in DRM/DCP and in a later ordinary read-only Mutter
query (external color-mode1). An optical HDR badge was not established in the
selected new front/right startup frames. Badge absence alone is not a failure.
A separate ordinary temporary SDR-to-HDR diagnostic has now completed on the
right port. Exactly one SDR request and one HDR request returned successfully.
All35 state samples preserved the external timing, internal display and attachments:
baseline PQ, then SDR without HDR metadata, then PQ again. The DCP selected
color71/eotf0 followed by color78/eotf2 at the unchanged timing60, RGB10. All eight
callback claims remained current source3/claim3; no source-clock reconfiguration
was observed or required for this color-only case. Final Mutter color-mode1 and
DRM PQ/BT.2020 agreed. All reported graph loss was zero and owned capture/worker
children closed normally, with no automatic retry or restoration request.

The continuous camera stream contained309 contiguous buffers, three empty; all306
nonempty frames decoded. Original post-HDR frames270 and300 show visible wallpaper;
transition frames were black. An HDR badge was not established. This is a qualified
software color transition and return to picture, without an optical HDR verdict.
It neither proves that the initial PQ startup was defective nor motivates a
monitor-specific toggle workaround. The original right startup proof is unchanged.

All seven Apple read-only guards, original Linux boot bundles, current86 and
rollback ownership remain protected. Excluded sources remain excluded. No human
review, DCO or whole-history provenance certification is asserted. No PR.

| Color diagnostic evidence | SHA256 |
| --- | --- |
| Current display after the color cycle |b14bb58ba64c761985148d5f0416f484988cd01ab0db53558859c1b5d6ee25f0|
| Independent actual review |af58464acf048ca7f107d7579fb956ff1af06b64f3be8b3c28f83eddd4191766|
| Closed runtime ownership proof |b6882b031fd7872676d83b9186a0b5431769f45d555a50ed67bd130dc65becd2|
