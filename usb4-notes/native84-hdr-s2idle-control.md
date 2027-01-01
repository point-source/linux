# Native84 HDR sleep, retirement and reconnect control

Audience: For LLMs. Assisted-By: LLM. One experimental case; no PR, production
reliability, physical link-conformance or universal-monitor claim. Kernel source
remains805fd8e916a1a5abaca26e4a711c3786083dd4d2. No reboot or cable move.

A new rear-left reconnect after the independently cleaned countdown trial
acceptedHBR3x4 and native384-byte EDID with valid checksums. Its first DCP mode
was5120x2160@72, RGB10, PQ/BT2020. The compositor retained its temporary HDR
choice; no new HDR setter, saved-profile or EDID override was used. Camera700
contiguous sequences contained11 zero-byte error buffers, retained as evidence;
nonempty JPEG boundaries were valid and an inspected original frame showed video.
Full observer/camera/journal closure returned0 with no reported graph loss.

One normal s2idle request then used a held CLOCK_BOOTTIME_ALARM descriptor and
an independently owned120-second plug-side OFF countdown. Actual PM success
increased0→1 with fail0, and matched trace phases completed device suspend,
machine sleep, resume and thaw. BOOTTIME−MONOTONIC increased about18.441828s.
The owned alarm expired once; the only recorded wake-source activation within
the machine-suspend interval was the normal RTC/watchdog source. This supports
an alarm-associated wake in this case, not a sole-cause or future-wake guarantee.

The same source4/claim4 stayed current and ready. Normal clock reconfiguration
returned0 at8100x4; firmware accepted encoded rate30 and lane4. These software
and accepted-wire observations are distinct from physical waveform proof.
Both cached CRTCs were active after wake, with external72Hz PQ and the same
Mutter logical layout. A NEW postwake camera recorded1335 contiguous sequences,
including72 retained zero-byte error buffers and no malformed nonempty JPEG.
Original frame0 was black; frames90 and600 showed picture. Immediate video
recovery and independent internal-panel optical output were not established.

At120s the accepted independent countdown intentionally turned the LG OFF.
The capture continued through its normal drain: one releaseDisplay returned0
(about1.4ms), then published sticky0, route release0 and source/service/watch/
port cleanup. The old cookie4 remained its epoch watermark. Two earlier EBUSY
attempts waited for scanout drain. The exact owned rule was deleted and the table
verified empty. All48 graph loss counters were0; LIFE_END appeared once; all
capture children returned0 and owned cleanup had no errors. No retry occurred.

A separately qualified new ON then restored source5/claim5 directly at72Hz HDR,
HBR3x4 and native384-byte EDID. Its admission saw the previous owner already
clear. The camera recorded700 contiguous sequences with51 retained zero-byte
error buffers; a valid original frame480 showed picture. The observation camera
therefore worked, but its empty buffers remain a fixture limitation rather than
a claim of perfect USB/video health. Capture closure and graph loss checks passed.
LG remains live. Seven Apple read-only guards, Linux boot restoration, stock GRUB,
quiet test helpers, native EDID and saved profiles remain intact; macOS untouched.

Private one-case sleep/HDR/release proof SHA256:
899db4d1cbb651ca40d942e1f14155493486f3c629201b0a782cecbaf8d5826b.
Current restored ON/HDR proof SHA256:
5f5def588dd108b8b542a6179a6ce635ced8787e37524e7cbf66b9a48031c9d0.
Raw captures, camera images and identifying/private metadata stay local. Earlier
failed wrappers and the missed source3 release interval are preserved unchanged;
this successful later case does not relabel them as passes.

The next independent Linux software issue is the global tunnel-only callback
switch, which also captures unrelated native services. A service-owned dispatch
and native-callback drain design is under review; no new kernel code, default
flip or hardware claim is part of this note. Same-DCP native handback needs an
explicit lifecycle boundary rather than clearing a sticky route flag speculatively.
