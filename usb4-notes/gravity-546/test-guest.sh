#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-only
# For Humans. Use a native arm64 Linux build host. Run only the virtual guest.
set -euo pipefail
umask 077
export GIT_NO_LAZY_FETCH=1
here=$(dirname "$(realpath "$0")")
repo=$(git rev-parse --show-toplevel)
tree=$(git -C "$repo" rev-parse --verify '87f31fb59eed^{tree}')
jobs=${JOBS:-6}
pages=${GUEST_PAGE_KB:-4}
[[ $pages = 4 || $pages = 16 ]]
[[ $jobs =~ ^[1-9][0-9]*$ && $EUID -ne 0 && $(uname -m) = aarch64 ]]

work=$(mktemp -d)
work=$(realpath "$work")
printf 'Guest files and local logs in %s\n' "$work"
src=$work/src
out=$work/out
mkdir "$src" "$out"
git -C "$repo" archive "$tree" | tar --no-same-owner -xf - -C "$src"

cp "$here/arm64.config" "$out/.config"
if [[ $pages = 16 ]]; then
	"$src/scripts/config" --file "$out/.config" --disable ARM64_4K_PAGES \
		--enable ARM64_16K_PAGES
fi
build=(make -C "$src" O="$out" ARCH=arm64 CC=clang)
"${build[@]}" olddefconfig >"$work/config.log" 2>&1
for option in "ARM64_${pages}K_PAGES" RUST KUNIT KASAN PROVE_LOCKING DEBUG_ATOMIC_SLEEP \
	DRM_APPLE DRM_APPLE_KUNIT_TEST DRM_APPLE_KUNIT_RESUME_TEST \
	DRM_KUNIT_TEST_HELPERS USB4 USB4_APPLE_SOC USB4_KUNIT_TEST \
	MUX_APPLE_DPXBAR MUX_APPLE_DPXBAR_KUNIT_TEST PHY_APPLE_CIO4 PHY_APPLE_DPTX; do
	grep -qx "CONFIG_$option=y" "$out/.config" || {
		printf 'Missing CONFIG_%s\n' "$option" >&2
		exit 1
	}
done
"${build[@]}" -j"$jobs" Image >"$work/build.log" 2>&1

timeout -k 5 240 qemu-system-aarch64 -nodefaults -machine virt \
	-accel tcg -cpu max -smp 4 -m 2048 -kernel "$out/arch/arm64/boot/Image" \
	-append 'kunit.enable=1 kunit.filter_glob=[at]* console=ttyAMA0 kunit_shutdown=reboot' \
	-nographic -nic none -serial stdio -no-reboot >"$work/guest.log" 2>&1

bash "$here/check-guest.sh" "$work/guest.log"
