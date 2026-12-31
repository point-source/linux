# Gravity USB4 DisplayPort roadmap

Audience: For LLMs. Read the [provenance notice](provenance-hold.md); excluded resource/audio work remains held. No PR.

| Area | Current evidence | Next functional step |
| --- | --- | --- |
| Direct video | Native81 left-back accepted HBR3x4 and72Hz/30Hz SDR modesets, then lost HPD. Front-left accepted configuration/HPD but had no EDID/mode. No current visible-video success. | Native82 whole-domain synchronization comparison on unchanged resources; fix the demonstrated failed dependency. |
| Domain timing | Generic147-case source has a native82 build and4,938-module package. | New82 boot, actual observer qualification and held-domain ordering/video observations. |
| Resources/ports | Independent sibling Gravity facts support optional resources; target default DT unchanged. Port behavior differs. | Resolve target provider/routing with admissible evidence; original target metadata is missing. |
| Modes/HDR/IRQ | Earlier experiments reached72Hz PQ HDR. Current independent81 selected SDR before HPD loss; profile identity mismatch is separate. | Recover video, then normal HDR and HPD service/teardown; other sinks and simultaneous displays remain unqualified. |
| Wake/power | Source audit distinguishes ordinary suspend teardown from retained S4 restore; observed wake failures remain unresolved. | Observe the failed resume stage after direct video works; no blanket delay. |
| Dock/data/PCIe | Earlier experimental USB/Ethernet/hotplug evidence, not complete current-source qualification. | Dock topology/resource/error handling and efficient native IRQ/bridge power. |
| Audio | Disabled; excluded draft held. | Admissible resource and activation contract. |
| Unattended iteration | Visible same-session autostart/automatic login configured; dummy TTY/auth test passed. | Validate next real82 reboot; Git keyring may need owner unlock. |
| Contribution | Independent topics/results pushed, failures preserved. | Functionality, broader regressions, focused cleanup/bindings/review; owner confirmation before PR. |

See [initial attachment](native81-initial1.md), [30Hz control](native81-mode30.md), [front-left control](native81-frontleft1.md), [native82 preparation](native82-preparation.md) and [visible resume](visible-session-resume.md). Native82 is a bounded hypothesis test. Preserve macOS, stock default and exact rollback. Never reuse consumed actors or readiness receipts.
