# Gravity USB4 DisplayPort roadmap

Audience: For LLMs. Read the [provenance notice](provenance-hold.md); excluded resource/audio work remains held. No PR.

| Area | Evidence now | Next functional step |
| --- | --- | --- |
| Direct video | Independent native82 fresh front-left attachment produces visible5120x2160~72Hz RGB10 SDR with native EDID/linkGOOD. | Front-left/same-port HDR works. Left-back82 still lacks DPRX completion despite checked timing promotion; next same-image boot-policy control. |
| HDR | Standard temporary compositor request selects unchanged72Hz RGB10 BT.2020/PQ; metadata/link/EDID persist and camera shows output. | Saved preference identity and reattachment behavior; no calibrated HDR/badge claim. |
| Domain timing | Generic147-case topic built/installed. Actual82 uses HiFi-Bi startup/no-change admission; held-update code was not exercised. | Left-back exercises checked held/wait/release before allocation but still fails. Independent startup-deadline draft5892f69 built/tested, remains uninstalled. |
| Lifecycle | Prior mixed-port81 stalled before DPRX completion. Source audit found request/release asymmetry, but no stale completion fault proved. | Reused front-left82 succeeds without bootstrap callbacks; left-back82 fails. No request/release patch justified by asymmetry. |
| Resources/ports | Independent sibling Gravity facts support optional resources, default target DT unchanged. | Resolve target provider/routing with admissible evidence; original target metadata still missing. |
| Wake/power | Suspend teardown differs from retained S4 restore; historical wake failures unresolved. | Observe/fix demonstrated resume stage after direct lifecycle works. |
| Dock/data/PCIe | Earlier experimental evidence, not full current-source qualification. | Dock topology/resource/error handling, native IRQ and efficient bridge power. |
| Audio/concurrent sinks | Audio disabled/excluded draft held; broad multi-sink coverage absent. | Admissible resource/activation contract and broader functional hardware coverage. |
| Unattended iteration | Real82 boot verified automatic login/visible saved-session TTY, restoration and guards. | Cold-boot Git keyring needed normal owner unlock; encryption unchanged. |
| Contribution | Independent topics and previous sanitized results pushed; functional results committed and publication resumes after normal unlock. | Functionality/regressions, focused cleanup/bindings/review; owner confirmation before PR. |

See [actual82 attachment](native82-first-attachment.md), [normal HDR](native82-hdr72.md) and [visible resume](visible-session-resume.md). These short functional results do not establish all-monitor compatibility, absence of fast artifacts or standards conformance. Preserve macOS, stock default and rollback; never replay consumed scopes or readiness.
