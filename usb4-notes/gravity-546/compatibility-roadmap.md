# Gravity USB4 DisplayPort compatibility roadmap

Native79 passes the tested T6041 front-left LG and downstream-dock path. [Detailed results](native79-result.md) include real peripheral traffic, hotplug and uninterrupted wake. The kernel remains a development build.

| Area | Status | Next work |
| --- | --- | --- |
| Video | Native EDID, automatic guarded HBR3×4 and 72 Hz RGB10/PQ HDR work on LG. | Other sinks, ports and chains. |
| Dock hotplug | Arrival/removal/reinsert and real USB/Ethernet traffic pass with host-scoped polling and global polling disabled. | Native interrupt delivery and mixed-host coverage. |
| Wake | All 13 bridges stay D0; endpoints use normal D3hot. Real data and optical recovery pass with default policies. | Efficient bridge D3 and wider wake coverage. |
| Other ports | Connector/PHY/DCP graphs resolve; two DP input descriptions are missing locally. Public Linux descriptions supply candidate identities. | Resource-only candidate and physical port trials, keeping timing policy controlled. |
| Other displays/topologies | LG direct and downstream dock qualified here; Dell unavailable. | Dell regression, upstream-dock display routing and additional sinks. |
| HPD service IRQ | Initial acknowledgment and guarded forwarding exist; actual sink-service coverage remains unexercised. | Observe real service through normal driver paths. |
| Audio | LPCM advertised, but no Apple DP ALSA sink; T6041 DMA/graph/service ownership gaps remain. | Qualify resources/routing, then generic PCM/jack. |
| Advanced formats | RGB10 SDR and PQ HDR tested. | Qualify/implement DSC, MST, VRR, other depths/formats and concurrent displays. |
| Production | Private qualification flags and conservative power policy remain; no PR. | Normalize capabilities/activation, maintainer review and wider hardware qualification. |

Host-scoped polling removes the global override, not periodic wakeups. Existing first-poll timing remains. Bridge D0 also costs power; no battery improvement is claimed. No additional stability soak is queued without evidence of failure. Preserve source/service ownership and teardown checks.
