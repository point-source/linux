# Native83 front-left receiver startup regression

Audience: For LLMs. Assisted-By: LLM. Experimental results; no PR or conformance certification.

The same native83 source e9805d8e7d06ce850f943408db450631b3fa4f6a previously produced first 72Hz RGB10 SDR, temporary PQ HDR and automatic warm 72Hz HDR on the left-back host with global CLx enabled. The completed front-left cable move is followed by two fresh, separately observed ON attempts: the first after the port handover, and one controlled same-port OFF/ON. Both fail before receiver completion. The internal display and independent right USB camera remain active.

| Evidence | First front-left | Same-port reconnect |
| --- | --- | --- |
| Capture runtime |56.396s|56.921s|
| Captures closed / process status |clean / all0|clean / all0|
| Reported function-graph loss |0|0|
| Accepted source link |HBR3 x4|HBR3 x4|
| Receiver timeout returns |795|797|
| Receiver completion / native EDID / external mode |absent /0 bytes/absent|absent /0 bytes/absent|

Fresh typed, graph and camera readiness preceded each once-only ON. Services remained isolated; native EDID overrides empty, max_refresh30, kernel/policy/profiles unchanged, OWC and HDMI out. Source/provider/physical-clock/host-HPD software replies succeeded with matching current source ownership. Successful software returns do not establish an active physical stream. Residual cached PQ metadata is not a video result.

The first front-left child was actually OFF and executed fresh HiFi-Bi startup in3.497ms. It did not adopt an already-enabled Bi child. DP preparation followed about309ms later; held promotion was not exercised. Checked CLx admission found an empty endpoint union, so nonzero inherited-state clearing was not demonstrated.

The root-disable function ignores its underlying rate-write return. That source limitation initially left the stop result ambiguous. The second capture added scalar request/result observation and normal-driver configuration-write function graph coverage. The root rate-zero write returned0; child rate16 returned0. No raw register access or forced timing operation occurred. This rules out an observed rate-write error in that attempt, without certifying physical clock behavior. No speculative error-propagation patch is credited as a fix.

The same-port failure excludes a failure limited to the single immediate port handover, but does not exclude state surviving the relay cycle. Next planned control is a NEW uniquely owned same-kernel fresh boot with front-left as the first attached display. No old boot attempt may be replayed. This keeps driver code and hardware placement fixed while changing boot history. A fresh compact boot entry must satisfy the ARM64 command-line budget and complete persistent/retired-unit checks before arming.

Observer correction: the cable-move observer's BPF lifetime was120s while its wrapper permitted600s. The advertised8-minute move coverage was therefore incorrect. The owner acknowledged the move after that observer had closed; actual move time and continuous trace coverage are unknown. Subsequent ON captures had their own fresh complete readiness. The move itself is not claimed as continuously traced. Future physical instructions must be prepared in advance and issued within60 seconds of owner availability, with every observer layer covering the advertised response window.

Clean-room inputs remain the admitted Gravity/Linux source, official standards and independently recorded hardware observations. The Aurora provenance hold is unchanged. Raw logs, camera, identity, signing material and machine-specific authority stay private. No sleep/reboot, code change, PR or compatibility certification occurred in these two tests.
