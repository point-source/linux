# Gravity USB4 DisplayPort roadmap

Audience: For LLMs. Source and offline evidence are distinguished from working hardware support.

Read the [provenance notice](provenance-hold.md). The withdrawn native #80 resource additions and external-influenced audio/private-interface work remain excluded. Independent work does not certify or rehabilitate those changes.

| Area | Current evidence | Next functional step |
| --- | --- | --- |
| First DP attachment | Generic early-promotion source 410b42c, 77 KUnit cases, production objects and native #81 build complete. Current saved left-back logs end in LowRes, making this a relevant hypothesis. | One fresh #81 attachment with continuous timing/provider/AUX/training/video observations. Confirm actual mode changes and outcomes. |
| Domain timing and compatibility | Separate generic source bc72e494 passes 147 ARM64 KUnit cases and production object builds. It fixes required-path validation, legacy participant handling, zero-write retries and real non-TSP startup. | Native qualification after the smaller #81 experiment; retain the same resource description for comparisons. |
| T6041 resources and ports | Independent Gravity J616c hardware facts support an optional SoC include; default J614c DT remains unchanged. An explicit private wrapper and both DTBs build. | Qualify target provider/route behavior on one port, then compare ports. Original target metadata and board-routing questions remain separate. |
| Existing video | Earlier experimental front-left records contain 72 Hz PQ HDR. They do not establish all-port or generic monitor compatibility. | Recover this through the independent source and normal kernel startup, then test other sinks and docks. |
| Wake and low power | Source audit distinguishes ordinary suspend, retained CL2/ALPM, new Enhanced startup and hibernation. Ordinary suspend removes tracked DP; hibernation can restore retained DP directly. | Observe one ordinary wake, then fix the demonstrated stage. New Enhanced enable, discovery and S4 need checked ordering/quiescence; no blanket delay is justified. |
| Dock/data and PCIe | Earlier experimental records include USB/Ethernet and hotplug. Efficient bridge power and native IRQ behavior remain open. | Qualify dock topology and resource/error handling after direct video works. |
| Service IRQ, formats and concurrent displays | Partial experimental coverage only. | Check native HPD service, teardown, mixed/legacy paths, multiple DP streams, HDR/color limits and audio independently. |
| Audio | Disabled; excluded draft remains quarantined. | Derive resources and the complete role/activation contract from admissible evidence before implementation. |
| Contribution readiness | Independent topics and sanitized evidence are pushed. No PR is open. | Hardware qualification, focused cleanup, bindings/review and broader regressions after functional gaps close; owner confirmation before PR. |

Native #81 is installed and armed for its first one-shot boot; the stock default and #79 rollback remain intact. The separate 147-case source is uninstalled. First81 attachment and standards conformance remain unqualified. See [the preboot checkpoint](boot81-readiness.md). See [the build checkpoint](independent-preparation-81.md), [the generic transaction topic](held-tmu-timing-draft.md) and [the restoration audit](generic-resume-audit.md).

The immediate boundary is one coordinated #81 reboot/login followed by one observed monitor power-on. Preserve both macOS installations, original boot bundles, stock default and #79 rollback. Never replay a consumed attempt or use an old tracing-readiness receipt.
