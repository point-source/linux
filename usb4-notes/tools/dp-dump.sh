#!/bin/bash
# Dump USB4 config space (router, adapter regs, path entries) for the DP
# tunnel 0:5 <-> 101:10 while it is up, for a diff against a macOS dump.
# Run as root with the dock chain plugged in and the DP tunnel activated.
set -u
D=/sys/kernel/debug/thunderbolt
OUT=/home/user/src/build-logs/pcie/dp-dump-$(date +%H%M%S).txt
n=$(ls -d $D/*-0 2>/dev/null | while read r; do [ -d ${r%-0}-101 ] && basename ${r%-0}; done | head -1)
[ -n "$n" ] || { echo "no domain with router 101 found (dock plugged in?)"; exit 1; }
{
	echo "# uname: $(uname -r)  cmdline: $(cat /proc/cmdline)"
	echo "# apple_dp_quirks=$(cat /sys/module/thunderbolt/parameters/apple_dp_quirks)"
	for r in 0 1 101; do
		echo "== router $n-$r regs"; cat $D/$n-$r/regs
	done
	for rp in 0:1 0:5 1:1 1:3 101:1 101:10; do
		r=${rp%:*}; p=${rp#*:}
		echo "== $n-$r port$p regs"; cat $D/$n-$r/port$p/regs
		echo "== $n-$r port$p path (valid entries)"
		awk '!/^#/ && ($2 % 2) == 0 { if (strtonum($4) >= 0x80000000) { getline nxt; print; print nxt } }' $D/$n-$r/port$p/path
	done
} > $OUT 2>&1
echo "wrote $OUT ($(wc -l < $OUT) lines)"
