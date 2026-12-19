#!/bin/bash
# USB4 DP tunnel DPRX experiments on 7.3.0-tbpcie+ (DP experiment build).
# Usage (as root):
#   dp-test.sh cm <mask>        set thunderbolt.apple_dp_quirks=<mask>, then REPLUG the
#                               dock when told; reports whether DPRX_DONE sets.
#                               CABLE=<hex> (env) sets thunderbolt_apple.cable_info_or.
#   dp-test.sh dcp [dcp] [vword cword target]
#                               quirks $QUIRKS (env, default 0), dptx_bypass_phy=1, REPLUG when told, then send
#                               validateConnection/connectTo/requestDisplay on <dcp>
#                               (default 606e00000.dcp: the DCP the DT wires to the atc1
#                               crossbar; 3a2e00000 is HDMI), words from run48. env CABLE.
#                               report DPRX_DONE, then send setHPD(1) and report again.
#                               PHY=1 (env) also does the macOS atc1 PHY writes first (iomem=relaxed).
#   dp-test.sh phy [read]       (needs iomem=relaxed) replug, then write the macOS ATC PHY
#                               values core+0x7000=0x280001, power+0x14=0x90 x4; "read" only reads.
#   dp-test.sh lane [val]       replug, then write host lane adapter 0:1 ADP_CS_4 (default
#                               0x4b300000, the run33 macOS value) and watch DPRX.
#   dp-test.sh lc               replug, then write the run33 lead F values on the dock and
#                               Dell (LC SX_CTRL, r101 0x2c0, r101 0x29) and watch DPRX.
#   dp-test.sh xbar [read]      (iomem=relaxed) replug, then write atc1 dpxbar+0x30 = 0 twice
#                               as macOS does before DPRX_DONE (env QUIRKS, CABLE).
#   dp-test.sh xpwr [write]     keep the atc1 crossbar powered (runtime PM) across a replug;
#                               "write" also writes dpxbar+0x30 = 0 x2 if powered. env QUIRKS, CABLE.
#   dp-test.sh xbar is UNSAFE when the crossbar is runtime-suspended (SError panic).
#   dp-test.sh status           print DP IN 0:5 / DP OUT 101:10 DP registers now.
#   DPIN=1 (env, dcp mode)      run50 atc1-dpin0 (0x389e50000) writes after AE|VE: +0x8 = 3,
#                               +0x4/+0x0 read and written back, then +0xc 1 -> 0 before the
#                               DCP calls (DPINC=after: right after the connect write instead).
#   HPD=0|1 (env, dcp mode)     force appledrm.dptx_hpd_support (macOS answers 1 on dcpext0).
#   dp-test.sh dpin             read atc1-dpin0 +0x0..+0x10 now (only while DP IN AE|VE is set).
set -u
LOG=/home/user/src/build-logs/pcie/dp-test.log
D=/sys/kernel/debug/thunderbolt
TBP=/sys/module/thunderbolt/parameters
say() { echo "$(date +%T) $*" | tee -a $LOG; }

dom() {
	journalctl -k -b --no-pager | grep "(DP): activating" | tail -1 | grep -oE "[0-9a-f]+\.nhi" |
	while read nhi; do for d in /sys/bus/thunderbolt/devices/domain*; do
		readlink -f $d | grep -q $nhi && basename $d | tr -dc 0-9; done; done
}
reg() { # $1=router dir $2=port ("x" = router regs) $3=dword offset (hex, no 0x)
	local f=$D/$1/port$2/regs; [ "$2" = x ] && f=$D/$1/regs
	awk -v o="0x$(printf %04x $((16#$3)))" '$1==o{print $5}' $f 2>/dev/null
}
dprx() { # prints DP_COMMON_CAP of DP IN 0:5
	local n; n=$(dom); [ -n "$n" ] || { echo none; return; }
	reg $n-0 5 10
}
outr() { # router holding the DP OUT: 101 with the dock, 1 with the Dell direct
	if [ -d $D/$1-101 ]; then echo 101; else echo 1; fi
}
counters() { # AUX hop counters (apple_dp_quirks bit 13); non-zero dwords only
	local n=$1 o; o=$(outr $n)
	for rp in 0:5 0:1 1:3 1:1 $o:1 $o:10; do
		local r=${rp%:*} p=${rp#*:} f
		f=$D/$n-$r/port$p/counters; [ -r $f ] || continue
		say "counters $r:$p: $(awk '!/^#/ && $4 != "0x00000000" {printf "%s=%s ", $1, $4}' $f)"
	done
}
status() {
	local n o; n=$(dom); o=$(outr $n); say "domain $n, DP OUT router $o, quirks $(cat $TBP/apple_dp_quirks) cable_info_or=$(cat /sys/module/thunderbolt_apple/parameters/cable_info_or 2>/dev/null)"
	say "DP IN 0:5   CS_0=$(reg $n-0 5 9) CS_2=$(reg $n-0 5 b) CS_3=$(reg $n-0 5 c) CS_4=$(reg $n-0 5 4) LOCAL=$(reg $n-0 5 d) REMOTE=$(reg $n-0 5 e) COMMON=$(reg $n-0 5 10)"
	say "DP OUT $o:10 CS_0=$(reg $n-$o 10 39) CS_2=$(reg $n-$o 10 3b) CS_3=$(reg $n-$o 10 3c) LOCAL=$(reg $n-$o 10 3d) REMOTE=$(reg $n-$o 10 3e)"
	say "DP IN 0:5 AUX hop8 = $(awk '$1=="0x0010"||$1=="0x0011"{printf "%s ",$4}' $D/$n-0/port5/path 2>/dev/null)(macOS: 0x8004080a 0x03801201)"
}
wait_replug() {
	local since; since=$(date '+%Y-%m-%d %H:%M:%S')
	say ">>> UNPLUG and REPLUG the dock chain now (same left port) <<<"
	for i in $(seq 1 900); do
		if journalctl -k --since "$since" --no-pager | grep -q "(DP): activating"; then
			# the log line comes before activation; wait for DP IN AE|VE instead
			local n j v; for j in $(seq 1 60); do
				n=$(dom); v=$(reg $n-0 5 9)
				[ -n "$v" ] && [ $(( v & 0xc0000000 )) -eq $(( 0xc0000000 )) ] && { say "DP IN AE|VE set ($v)"; return 0; }
				sleep 0.05
			done
			say "DP IN AE|VE not seen 3 s after activation log"; return 0
		fi
		sleep 0.1
	done
	say "no DP tunnel activation seen in 90 s"; return 1
}
watch_dprx() { # $1 seconds
	for i in $(seq 1 $(( $1 * 5 ))); do
		v=$(dprx); [[ $v =~ ^0x[0-9a-f]+$ ]] && [ $(( 16#${v#0x} >> 31 )) -eq 1 ] && { say "DPRX_DONE SET: DP_COMMON_CAP=$v after ~$((i/5)) s"; return 0; }
		sleep 0.2
	done
	say "DPRX_DONE not set after $1 s (DP_COMMON_CAP=$(dprx))"; return 1
}

MM=/usr/local/sbin/mmio32; [ -x $MM ] || MM=/home/user/src/build-logs/pcie/mmio32
DPIN0=389e50000
dpin_ok() { # atc1-dpin0 is only touched while the DP IN adapter is enabled (ACIO powered)
	local n v; n=$(dom); v=$(reg $n-0 5 9)
	[ -n "$v" ] && [ $(( v & 0xc0000000 )) -eq $(( 0xc0000000 )) ] && return 0
	say "dpin0: DP IN 0:5 AE|VE not set (CS_0=$v), refusing raw MMIO"; return 1
}
dpin_r() { $MM $(printf %x $((16#$DPIN0 + $1))) | tail -1 | awk "{print \$NF}"; }
dpin_w() { $MM $(printf %x $((16#$DPIN0 + $1))) $2 | tail -1 | awk "{print \$NF}"; }
dpin_dump() { say "dpin0: +0=$(dpin_r 0x0) +4=$(dpin_r 0x4) +8=$(dpin_r 0x8) +c=$(dpin_r 0xc) +10=$(dpin_r 0x10)"; }
dpin_enable() { # run50 order, 0.12 s after AE|VE
	dpin_ok || return 1
	dpin_dump
	say "dpin0 +8: $(dpin_r 0x8) -> $(dpin_w 0x8 3)"
	local a b; b=$(dpin_r 0x4); a=$(dpin_r 0x0); say "dpin0 +0=$a +4=$b (macOS: 0x5 0x1)"
	dpin_w 0x4 ${b##* } >/dev/null; dpin_w 0x0 ${a##* } >/dev/null
	dpin_dump
}
dpin_clear_c() { # run50: while answering GET_SUPPORTS_HPD, +0xc read 1, written 0, +0x10 read
	dpin_ok || return 1
	say "dpin0 +c: $(dpin_r 0xc) -> $(dpin_w 0xc 0); +10=$(dpin_r 0x10)"
}

case "${1:-}" in
dpin) dpin_ok && dpin_dump ;;
cm)
	echo "${2:?mask}" > $TBP/apple_dp_quirks
	CI=/sys/module/thunderbolt_apple/parameters/cable_info_or
	[ -w $CI ] && echo "${CABLE:-0}" > $CI
	say "== cm test, apple_dp_quirks=$(cat $TBP/apple_dp_quirks) cable_info_or=$(cat $CI 2>/dev/null)"
	wait_replug && { status; watch_dprx 10; status; counters $(dom); journalctl -k -b --no-pager -o cat | grep -E "apple: |DP resource|cable info|Lane init parmas|TMU CONFIGURED|at_rt" | tail -12 | tee -a $LOG; }
	;;
phy)
	# run33/run48: right after DP IN AE|VE macOS writes, on the port's ATC PHY,
	# core+0x7000 (TX_DP_CTRL0) = 0x280001 and power+0x14 = 0x90 (x4).
	# Left port in domain 0 = atc1: core 0x38b000000, power 0x38b200000.
	M=/usr/local/sbin/mmio32; [ -x $M ] || M=/home/user/src/build-logs/pcie/mmio32; C0=${ATC_CORE:-38b000000}; P0=${ATC_POWER:-38b200000}
	R1=$(printf %x $((16#$C0 + 0x7000))); R2=$(printf %x $((16#$P0 + 0x14)))
	echo "${QUIRKS:-0}" > $TBP/apple_dp_quirks
	say "== phy test, quirks $(cat $TBP/apple_dp_quirks), regs $R1 $R2"
	say "before: $($M $R1 | tail -1) / $($M $R2 | tail -1)"
	[ "${2:-}" = read ] && exit 0
	wait_replug && {
		say "after activation: $($M $R1 | tail -1) / $($M $R2 | tail -1)"
		say "$($M $R1 280001 | tr '\n' ' ')"
		say "$($M $R2 90 4 | tr '\n' ' ')"
		status; watch_dprx 10; status
	}
	;;
lane)
	# run33: macOS writes host lane adapter 0:1 ADP_CS_4 = 0x4b300000 (bit 30 set,
	# LCK bit 31 clear) during DP path setup; Linux reads 0x8b300000 at init.
	# Dock lane adapters 1:3 and 101:1 get ADP_CS_4 = 0x0780000e from macOS.
	VAL=${2:-0x4b300000}
	echo "${QUIRKS:-0}" > $TBP/apple_dp_quirks
	say "== lane test, quirks $(cat $TBP/apple_dp_quirks), 0:1 ADP_CS_4 <- $VAL"
	wait_replug && {
		n=$(dom)
		say "ADP_CS_4 now: 0:1=$(reg $n-0 1 4) 1:3=$(reg $n-1 3 4) 1:1=$(reg $n-1 1 4) 101:1=$(reg $n-101 1 4) (macOS: 0x4b300000 0x0780000e - 0x0780000e)"
		echo "0x4 $VAL" > $D/$n-0/port1/regs; say "write rc=$?"
		say "0:1 ADP_CS_4 = $(reg $n-0 1 4)"
		status; watch_dprx 10; status
	}
	;;
lc)
	# run33 lead F: macOS writes these on the dock (r1) and the Dell (r101) at plug.
	# Linux values: r1 1a9/2a9 = 40010160, r101 1a9 = 40010160, 2a9 = 00000160,
	# 2c0 = 80000002, 29 = 00005e05. Dock chain only (routes 1 and 101).
	echo "${QUIRKS:-0}" > $TBP/apple_dp_quirks
	say "== lc test (lead F), quirks $(cat $TBP/apple_dp_quirks)"
	wait_replug && {
		n=$(dom)
		say "before: r1 1a9=$(reg $n-1 x 1a9) 2a9=$(reg $n-1 x 2a9) r101 1a9=$(reg $n-101 x 1a9) 2a9=$(reg $n-101 x 2a9) 2c0=$(reg $n-101 x 2c0) 29=$(reg $n-101 x 29)"
		for w in "1 0x1a9 0x20110160" "1 0x2a9 0x60110160" "101 0x1a9 0x60110160" "101 0x2a9 0x20000160" "101 0x2c0 0x00000002" "101 0x29 0x00005e01"; do
			set -- $w; echo "$2 $3" > $D/$n-$1/regs; say "r$1 $2 <- $3 rc=$?"
		done
		say "after: r1 1a9=$(reg $n-1 x 1a9) 2a9=$(reg $n-1 x 2a9) r101 1a9=$(reg $n-101 x 1a9) 2a9=$(reg $n-101 x 2a9) 2c0=$(reg $n-101 x 2c0) 29=$(reg $n-101 x 29)"
		status; watch_dprx 10; status
	}
	;;
xbar)
	# run33/run48: macOS writes atc1 dpxbar+0x30 (source select) = 0 twice
	# between DP IN AE|VE and DPRX_DONE. Needs iomem=relaxed.
	M=/usr/local/sbin/mmio32; [ -x $M ] || M=/home/user/src/build-logs/pcie/mmio32
	X=${XBAR_REG:-38b24c030}
	echo "${QUIRKS:-0}" > $TBP/apple_dp_quirks
	CI=/sys/module/thunderbolt_apple/parameters/cable_info_or; [ -w $CI ] && echo "${CABLE:-0}" > $CI
	[ "$(cat /sys/devices/platform/soc/38b24c000.mux/power/runtime_status)" = active ] || { say "xbar: crossbar runtime-suspended, refusing raw MMIO (use xpwr)"; exit 1; }
	say "== xbar test, quirks $(cat $TBP/apple_dp_quirks) cable_info_or=$(cat $CI 2>/dev/null)"
	say "before plug: $($M $X | tail -1)"
	[ "${2:-}" = read ] && exit 0
	wait_replug && {
		say "after activation: $($M $X | tail -1)"
		say "$($M $X 0 2 | tr '\n' ' ')"
		status; watch_dprx 10; status
		say "end: $($M $X | tail -1)"
	}
	;;
xpwr)
	# Keep the atc1 crossbar (power domain atc1_phymxwrap) powered through
	# runtime PM, then replug. Under Linux it is runtime-suspended during the
	# DP tunnel; macOS writes it before DPRX_DONE, so it is powered there.
	# Optional "write": also write dpxbar+0x30 = 0 twice after activation
	# (only while runtime_status is active; needs iomem=relaxed).
	XD=/sys/devices/platform/soc/38b24c000.mux
	M=/usr/local/sbin/mmio32; [ -x $M ] || M=/home/user/src/build-logs/pcie/mmio32
	echo "${QUIRKS:-0}" > $TBP/apple_dp_quirks
	CI=/sys/module/thunderbolt_apple/parameters/cable_info_or; [ -w $CI ] && echo "${CABLE:-0}" > $CI
	echo on > $XD/power/control
	sleep 0.2
	say "== xpwr test, quirks $(cat $TBP/apple_dp_quirks) cable_info_or=$(cat $CI 2>/dev/null) xbar control=$(cat $XD/power/control) status=$(cat $XD/power/runtime_status)"
	wait_replug && {
		st=$(cat $XD/power/runtime_status); say "xbar runtime_status after plug: $st"
		if [ "${2:-}" = write ]; then
			if [ "$st" = active ]; then
				say "0x30: $($M 38b24c030 | tail -1)"
				say "$($M 38b24c030 0 2 | tr '\n' ' ')"
			else
				say "NOT touching dpxbar: not active"
			fi
		fi
		status; watch_dprx 10; status
	}
	echo auto > $XD/power/control
	say "xbar control restored: $(cat $XD/power/control)"
	;;
dcp)
	DCP=${2:-606e00000.dcp}; V=${3:-2101}; C=${4:-170a2101}; T=${5:-8011}
	echo "${QUIRKS:-0}" > $TBP/apple_dp_quirks
	CI=/sys/module/thunderbolt_apple/parameters/cable_info_or; [ -w $CI ] && echo "${CABLE:-0}" > $CI
	echo 1 > /sys/module/appledrm/parameters/dptx_bypass_phy
	echo 1 > /sys/module/appledrm/parameters/compact_trace   # log EPIC callbacks and replies
	HP=/sys/module/appledrm/parameters/dptx_hpd_support
	[ -w $HP ] && echo "${HPD:--1}" > $HP
	say "== dcp test on $DCP words $V $C $T (quirks $(cat $TBP/apple_dp_quirks), dptx_bypass_phy=1, hpd_support=$(cat $HP 2>/dev/null), DPIN=${DPIN:-0} ${DPINC:-})"
	wait_replug && {
		if [ "${DPIN:-0}" = 1 ]; then
			sleep 0.1; dpin_enable
		fi
		if [ "${PHY:-0}" = 1 ]; then
			# macOS order: ATC PHY writes right after AE|VE, DCP calls ~0.2 s later
			M=/usr/local/sbin/mmio32; [ -x $M ] || M=/home/user/src/build-logs/pcie/mmio32
			say "$($M 38b007000 280001 | tr '\n' ' ')"
			say "$($M 38b200014 90 4 | tr '\n' ' ')"
			sleep 0.2
		else
			sleep 1
		fi
		status
		[ "${DPIN:-0}" = 1 ] && [ "${DPINC:-}" != after ] && dpin_clear_c
		echo "$V $C $T" > /sys/devices/platform/soc/$DCP/dptx_tunnel_test; say "connect write rc=$?"
		[ "${DPIN:-0}" = 1 ] && [ "${DPINC:-}" = after ] && dpin_clear_c
		watch_dprx 5 || { echo hpd > /sys/devices/platform/soc/$DCP/dptx_tunnel_test; say "hpd write rc=$?"; watch_dprx 8; }
		status
		counters $(dom)
		journalctl -k -b --no-pager | grep -E "dptx_tunnel_test|DPTXPort|$DCP" | tail -80 | tee -a $LOG
		[ "${DPIN:-0}" = 1 ] && dpin_ok && dpin_dump
		echo 0 > /sys/module/appledrm/parameters/compact_trace
		[ -w $HP ] && echo -1 > $HP
	}
	;;
status) status ;;
*) sed -n 2,40p "$0" | grep "^#" ;;
esac
