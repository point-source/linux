#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# For Humans. Run only in an arm64 Linux development environment.
set -euo pipefail
umask 077
export GIT_NO_LAZY_FETCH=1

here=$(dirname "$(realpath "$0")")
cd "$(git rev-parse --show-toplevel)"
display=$(git rev-parse --verify '47da9112516d^{commit}')
host=$(git rev-parse --verify '1cf543ad2385^{commit}')
base=$(git rev-parse --verify 'd88db0afbbce^{commit}')
git merge-base --is-ancestor "$base" "$host"

# Each base carries the same Apple point-to-point graph helper.
graph=include/linux/soc/apple/dp-graph.h
host_graph=$(git rev-parse --verify "$host:$graph")
display_graph=$(git rev-parse --verify "$display:$graph")
if [[ $host_graph != "$display_graph" ]]; then
	echo "Host and display connector checks differ"
	exit 1
fi
work=$(realpath "$(mktemp -d)")
echo "Keeping source, build and logs in $work"
src=$work/src
out=$work/out
mkdir "$src" "$out"

# Keep the display tree's standalone DPTX driver. Replace ATC and
# the connection manager together, dropping the earlier interfaces.
git archive "$display" | tar --no-same-owner \
	--exclude='drivers/thunderbolt' --exclude='drivers/phy/apple/atc-t*.h' \
	--exclude='include/linux/phy/apple-dp.h' -xf - -C "$src"
for file in Kconfig Makefile; do
	sed -n '/PHY_APPLE_DPTX/,$p' "$src/drivers/phy/apple/$file" >"$work/$file.dptx"
	test -s "$work/$file.dptx"
done

# Carry USB and Type-C dependencies of the host series. The DWC3
# endpoint API differs across release points, so take it as a unit.
git diff --name-only --no-renames --diff-filter=AM "$base" "$host" -- \
	drivers/usb/ drivers/spmi/ drivers/reset/reset-apple-cio.c \
	include/linux/usb/ ':(exclude)drivers/usb/dwc3/**' >"$work/dependencies"
mapfile -t deps <"$work/dependencies"
test "${#deps[@]}" -eq 25
git archive "$host" drivers/thunderbolt drivers/phy/apple drivers/usb/dwc3 \
	include/linux/thunderbolt.h include/linux/soc/apple/cio4.h "${deps[@]}" |
	tar --no-same-owner -xf - -C "$src"
for file in Kconfig Makefile; do
	{ echo; cat "$work/$file.dptx"; } >>"$src/drivers/phy/apple/$file"
done
test ! -e "$src/drivers/thunderbolt/apple-dp.h"
test ! -e "$src/drivers/usb/host/xhci-pci.c"

cp "$here/arm64-display.config" "$out/.config"
build=(make -C "$src" O="$out" ARCH=arm64 CC=clang)
"${build[@]}" olddefconfig >"$work/config.log" 2>&1
for opt in DRM_APPLE DRM_APPLE_KUNIT_TEST DRM_APPLE_KUNIT_RESUME_TEST \
	GPIOLIB DEBUG_FS KUNIT RUST KASAN PROVE_LOCKING USB4_KUNIT_TEST USB4_APPLE_SOC \
	MUX_APPLE_DPXBAR_KUNIT_TEST PHY_APPLE_CIO4 PHY_APPLE_ATC \
	PHY_APPLE_DPTX RESET_APPLE_CIO SPMI_APPLE TYPEC_SN201202X \
	TYPEC_TPS6598X USB_DWC3_APPLE USB_DWC3_DUAL_ROLE USB_XHCI_PLATFORM; do
	grep -qx "CONFIG_$opt=y" "$out/.config" || { echo "Missing $opt"; exit 1; }
done
echo "Building arm64 Image"
"${build[@]}" -j"${JOBS:-8}" Image >"$work/build.log" 2>&1
for symbol in tb_dp_source_listen tb_dp_source_prepare apple_cio4_dp_prepare \
	dptx_offer_source dptxep_fini_tunnel dcp_hdr10_preset __param_dp_tunnel; do
	grep -q " $symbol$" "$out/System.map" || { echo "Missing $symbol"; exit 1; }
done

for symbol in dptx_tunnel_test_store dev_attr_dptx_tunnel_test __param_lg_tunnel_wake \
	__param_dptx_hpd_support __param_dptx_max_link_rate_raw __param_tunnel_rgb8 \
	dev_attr_dp_prepare dev_attr_dp_source_id dp_prepare_store __param_dp_lab \
	__param_dp_auto_start __param_dp_auto_clock; do
	if grep -q " $symbol$" "$out/System.map"; then
		echo "Unexpected tunnel test control $symbol"
		exit 1
	fi
done

echo "Running KUnit under emulation"
log=$work/guest.log
timeout --kill-after=4 140 qemu-system-aarch64 -nodefaults -machine virt \
	-cpu max -accel tcg -smp 4 -m 2048 -kernel "$out/arch/arm64/boot/Image" \
	-append 'kunit.enable=1 kunit.filter_glob=[at]* console=ttyAMA0 kunit_shutdown=reboot' \
	-nic none -nographic -serial stdio -no-reboot >"$log" 2>&1
grep -E '^# Totals|^(not )?ok ' "$log"
if grep -E 'BUG:|WARNING:|Call trace:|Oops:|Kernel panic|deprecated workqueue|not ok ' "$log"; then
	exit 1
fi
for pair in apple-dcp-scanout:9 apple-dcp-color:4 apple-dcp-vblank:2 apple-dcp-resume:34 \
	apple-dcp-typec:2 thunderbolt:58 apple-display-crossbar:4; do
	suite=${pair%:*}
	n=${pair##*:}
	grep -Eq "^ok [0-9]+ $suite[[:space:]]*$" "$log"
	grep -Eq "^# $suite: pass:$n fail:0 skip:0 total:$n[[:space:]]*$" "$log"
done
