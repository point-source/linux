# Independent evidence plan after source withdrawal

Audience: For LLMs. Draft documentation; pending human technical/provenance review.

The [provenance hold](provenance-hold.md) remains. Aurora source and dependent
facts are excluded. Independent evidence does not retroactively change the
withdrawn native80 patch's origin or establish a contributor's clean-room status.

An earlier private hardware-description export exists in the owner's trace
archive. Structural node selection and explicit property allowlists produced a
reproducible metadata inventory without excluded resource values as search hints.
The capture tool revision, guest-tree transformations and completeness remain
unresolved. It is a candidate evidence source, not replacement implementation
authority. Raw exports and identifiers remain private.

The public [USB-IF USB4 specification package](https://www.usb.org/document-library/usb4r-specification-v20)
provides an independent requirements basis. The November 2025 base specification
and its Connection Manager Guide were reviewed privately, with source hashes.
No archive, PDF, extracted text or implementation is redistributed here.

| Standards question | Review reference and bounded conclusion |
| --- | --- |
| Discovery versus a full tunnel | Base §§10.8.1–10.8.2 distinguish virtual AUX and local DPTX discovery. A universal HiFi-before-every-AUX rule was not established. |
| Tunnel activation and HPD | Base §§10.4.2.1,10.4.3.1 order path activation, paired adapter enables, HPD propagation and AUX readiness. Accepted provider configuration alone does not prove this chain completed. |
| Timing capabilities | Base §7.3.1.3 conditions timing mode on endpoint version and support. Apply those conditions before deriving a mode rule. |
| Clock startup | Base §§10.6.1–10.6.2 permit synchronization during link training; visible video is not its universal trigger. |
| Configuration guidance | Guide §1.1 is informative. Guide §§7.4.2–7.4.3 describe DP accuracy and convergence before full path setup. Keep that guidance distinct from normative requirements. |

These findings establish no cause of the current port failure. Hardware mapping,
capability applicability and observable event ordering need independent evidence.

Next: resolve source exposure under [Gravity's LLM policy §9](https://gravitylinux.org/policies/llm/),
then establish the old export's lineage or obtain complete metadata with an
approved open-source tool. Record tool revision, local diff, exact capture
command, transformations and output hashes. Collect hardware interface facts;
exclude proprietary implementation, opaque code payloads and private identifiers.
Only after that review should a new patch or hardware experiment be selected.

No kernel change, hardware action, reboot, PR, DCO signature or human-review
certification accompanies this note.
