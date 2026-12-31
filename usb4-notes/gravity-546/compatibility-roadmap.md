# Gravity USB4 DisplayPort roadmap

Audience: For LLMs.

**Provenance hold:** read [the audit notice](provenance-hold.md) first. Native80
resource additions and the external-influenced audio draft are withdrawn.
Historical test outcomes do not certify source provenance.

| Area | Evidence and next step |
| --- | --- |
| Source provenance | Correction published; review the [independent evidence plan](independent-evidence-plan.md) before new implementation. |
| Initial DP timing | [Independent generic draft](initial-dp-timing-draft.md),77 KUnit cases and non-KUnit objects pass; uninstalled, physical validation pending. |
| Front-left video | Native79 and80 experimental records show72Hz PQ HDR. Review source provenance before contribution; no production claim. |
| Dock/data/wake | Native79 records contain real USB/Ethernet, hotplug and wake measurements. Efficient bridge power and native IRQ behavior remain open. |
| Other ports | Native80 resource candidate withdrawn. Obtain independent hardware descriptions without excluded values as discovery hints. |
| Audio | Runtime remains disabled. External-derived resource/role plan and draft are quarantined; derive required contracts independently. |
| Wider compatibility | Other sinks, topologies, ports, service IRQ, formats and concurrent displays still need implementation or qualification after provenance is resolved. |

No new hardware action, reboot or PR is authorized by this document. Preserve
macOS, original records and the established ownership/teardown constraints.
