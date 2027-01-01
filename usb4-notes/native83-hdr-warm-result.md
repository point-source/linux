# Native83 HDR and warm reconnect result

Audience: For LLMs. Experimental direct-chain qualification, not production support.

On the verified83 boot with global CLxY, a single temporary standard compositor
request changed only the external72Hz color mode. DCP reported the unchanged
5120x2160/849250kHz timing, RGB10, BT.2020 and PQ. Cached metadata EOTF2,
colorspace9, native384-byte EDID and linkGOOD agreed; an original camera frame
confirmed visible output after the transition. No saved profile, kernel parameter,
EDID override, power or reboot operation was part of the HDR scope.

One separate traced OFF and fresh guarded ON then tested the same left-back link
without another compositor request. Its FIRST DCP/cached mode was already72Hz
RGB10 PQ HDR; native EDID and visible camera output returned automatically.
Source2 accepted HBR3x4. Receiver completion followed HPD by522.095410ms. The
USB4 link reported two20Gb/s lanes each way, and the captured PCIe tunnel-error
IRQ counter remained0; the internal panel remained3024x1890 at120Hz.

HDR capture38.708s and warm-ON capture56.685s closed with all process codes0,
errornull, empty cleanup and zero reported trace-buffer loss. Camera indexes
retained original framing gaps and payloads privately. Neither long-term
stability, color calibration nor a physical HDR badge is certified.

The initial83 policy graph separately confirmed mask1, checked CLx admission
with an empty endpoint union, successful HiFi-Bi startup in1.550855ms, and DP
preparation in6.017us without the held promotion transaction. Root LowRes setup
succeeded; no root-disable call appeared in its newly covered window. Initial
DPRX completion followed HPD by517.282403ms. No nonzero inherited-state clearing
or resume branch was exercised. Global-CLx policy, mode and earlier boot state
remain coupled in the original failing comparison, so the physical cause is
not isolated and the held transaction receives no causal credit here.

Sourcee980 remains pushed on the owned experimental branch. The next physical
regression is the original front-left port, whose ordinary two-effect policy
is retained but whose inherited-state handling is now stricter. Its source is
prepared; no cable move, runtime authority or capture is claimed. Keep the
working left-back HDR output until the owner is ready and fresh tracing starts.

A source-only future boot-entry proposal shrinks options from2133 to1054bytes
and adds an explicit budget; caller/verifier integration is still pending.
The current consumed83 controller and entries remain unchanged.

The four official Gravity WIP heads were checked against current83: USB,
SPMI/Type-C and Thunderbolt heads are ancestors; ATC's two differing commit IDs
have complete trees identical to already included546 ancestors. No new branch
content needs merging from those observed heads. Official adt-collection HEAD
remainsdd901fa9f3d18ec681c0ea338192953ff522aec3 with no j614c path; the missing
original-target metadata remains unresolved through that public source.

The quarantine and all seven Apple guards remain in force. No PR, DCO,
human-review, production or conformance certification is claimed.
