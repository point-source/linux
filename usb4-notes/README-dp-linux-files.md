# Linux-side DP tunnel test files (For LLMs)

Written with LLM assistance. Collected on the j614c (T6041) running
`7.3.0-tbpcie+` (7.3.0-544 plus this branch's DT, the optional-PDF fix and
the WIP DP commits). Host names and the root UUID are redacted. Results
are summarised in `dp-tunnel-linux-findings.md`.

`linux-logs/`:
- `dp-test-2026-12-17_18.log`: output of every `dp-test.sh` run (cm,
  dcp, phy, lane modes), 2026-12-17 and 2026-12-18.
- `dp-dump-2026-12-18-142614.txt`: `dp-dump.sh` output with the DP tunnel
  0:5 <-> 101:10 up (dock chain, quirks 63). Thunderbolt debugfs format:
  router regs for 0/1/101, adapter regs and valid path entries (dword
  pairs) for 0:1, 0:5, 1:1, 1:3, 101:1, 101:10. Use it to diff against a
  macOS dump in the same layout.
- `acio-fw-syslog-dp-plugs-2026-12-18.log`: ACIO1 firmware syslog
  (forwarded through RTKit) plus DP tunnel activate/deactivate and DCP
  DPTX lines, 14:23:20 to 14:26:20. Covers the all-together dcp run, two
  Dell-direct plugs (0:5 <-> 1:10) and two dock plugs.

`tools/` (run as root on the test machine; paths are those of that machine):
- `dp-test.sh`: test driver. Modes: `cm <mask>`, `dcp` (env QUIRKS,
  PHY=1), `phy [read]`, `lane [val]`, `status`.
- `dp-dump.sh`: config-space dump of the DP path.
- `mmio32.c`: 32-bit /dev/mem peek/poke; needs `iomem=relaxed`.
