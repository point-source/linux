# For Humans — DisplayPort tunnel integration on Gravity CIO4

This is an experimental arm64 build for QEMU. Do not install it on a
laptop. The clock code has no hardware validation on this base. The
desktop policy, display controller integration and display quality tests
remain separate work.

## What is in this branch

The integration base combines these GravityLinux/linux tips.

| Topic | Revision |
| --- | --- |
| WIP_160-usb | 974ecdb6f984 |
| WIP_170-atc | eefb8f105811 |
| WIP_260-spmi-typec | 674fffe840e9 |
| WIP_270-thunderbolt | bfaa5a2ac960 |

The first change applies the same bandwidth accounting patch as the
standalone dp-link-budget topic. The second resolves the actual DP OUT
from a host DP IN under the domain lock. KUnit covers direct and chained
outputs, missing paths, the wait for receiver negotiation, an incorrect
root or input, disconnection and removal. A two-display test checks
that each input resolves its own output. Unplugging a router beyond
the dock must leave the display on the dock itself reachable.

The third change ports the opt-in lab clock to the standalone CIO4 PHY
in WIP_170-atc. The NHI and PHY must both be built in. The dp_lab
parameter defaults to off. The hardware checks restrict this experiment
to the measured front-left controller on j614c and four lanes of HBR2
or HBR3. A downstream monitor or dock model never selects a clock.
The code checks the controller, power links, active route, adapter
state, PHY mode and register ranges. The DP IN address and PLL sequence
are still specific to this controller. They need a hardware resource
binding and driver-owned sequencing before general use.

The branch also includes the two changes from usb4/tmu-start. New
bonded USB4 links starting in HiFi-Bi mode inhibit time sync at
both ports before posting the time. The parent responder is ready
before the child starts sending requests. Discovery and restore keep
their existing sequence.

The usb4/dp-static-budget change checks for exhausted bandwidth
in the direction of the video stream before creating a new static
tunnel. A zero limit can otherwise skip capability reduction.
The check leaves room for dynamic allocation and preserves the
legacy path. The KUnit case covers both video directions.

No lab timing pulses, downstream control overrides, desktop service or
manual link-rate override are part of this integration.

## Host source preparation

Some display sources need to start before the receiver signals
DPRX_DONE. On a new host DP tunnel the connection manager notifies
the NHI after enabling the paths and adapters, while receiver polling
is pending. The domain lock serializes this notification with teardown.
The driver receives a port number and an activation cookie. No borrowed
adapter pointer crosses the callback boundary. Loss revokes the cookie,
including when domain removal leaves a working tunnel programmed.
Discovery of existing video does not start preparation.

The CIO4 experiment records the cookie for its measured host input.
The notification itself leaves hardware alone. With dp_lab enabled,
the existing manual steps are checked against the activation and link
rate. The additional dp_auto_clock option defaults to off. Enabling it
lets the kernel perform both stages on the initial preparation request.
It checks power, route, adapter state, receiver state and rate again
before programming the clock. Separate clock and retry commands are
rejected in this mode. A failed clock attempt cannot be replayed.

Initial preparation leaves the input event and status words untouched.
The previous lab sequence sampled both words and wrote both back.
That could acknowledge a pending event before its owner handled it.
A local in-memory replay of the initialization block tried all pairs
of eight-bit values in the two words. Before the change, the block
read and wrote both words for every pair. Afterward it accessed neither.
This tests software access order only. The effect on real receiver
negotiation remains unmeasured.

This is an intermediate step. The first request and the crossbar,
display firmware and HPD sequence still need an external coordinator.
The legacy split interface cannot identify a stale userspace command
issued after another client has already prepared the replacement link.
A future firmware worker must keep the cookie captured at dispatch and
validate it on return. Firmware waits must stay outside the domain lock.

## Build prerequisites

The four tips alone lack two RTKit calls used by the standalone CIO4
and Apple Thunderbolt drivers. The build below applies three existing
Gravity changes from bits/010-soc in order, including the dependency of
the early crash log change. These patches stay outside the display
commits. Use a clean disposable checkout of this branch. Skip these
patches on a distribution tree that already supplies them.

```bash
set -euo pipefail
test -z "$(git status --porcelain)"
git fetch --no-tags https://github.com/GravityLinux/linux.git bits/010-soc
for rev in 65edc0a9c9e176e6049088accfd933686fe81e94 \
           8d9d1c93303b3e9abd52ed2ac74e96edfc3b5aea \
           08595abb7f848a34ad86b087f2609b272dad35f5
do
    git show --format= "$rev" | git apply
done
```

## Reproduce the arm64 tests

Run on an arm64 Linux build host with QEMU. Use a fresh output directory.
The first block builds the kernel and boots it in QEMU only.

```bash
out=$(mktemp -d)
cat > "$out/.config" <<'CONFIG'
CONFIG_ARCH_APPLE=y
CONFIG_MODULES=y
CONFIG_PCI=y
CONFIG_DRIVER_DEFERRED_PROBE_TIMEOUT=0
CONFIG_SERIAL_AMBA_PL010=y
CONFIG_SERIAL_AMBA_PL010_CONSOLE=y
CONFIG_SERIAL_AMBA_PL011=y
CONFIG_SERIAL_AMBA_PL011_CONSOLE=y
CONFIG_HW_RANDOM=y
CONFIG_USB=y
CONFIG_TYPEC=y
CONFIG_MAILBOX=y
CONFIG_APPLE_MAILBOX=y
CONFIG_PHY_APPLE_ATC=y
CONFIG_USB4=y
CONFIG_USB4_KUNIT_TEST=y
CONFIG_USB4_APPLE_SOC=y
CONFIG_EFIVAR_FS=y
CONFIG_KUNIT=y
CONFIG
make ARCH=arm64 O="$out" olddefconfig
grep -qx CONFIG_PHY_APPLE_CIO4=y "$out/.config"
make ARCH=arm64 O="$out" -j8 Image.gz
qemu-system-aarch64 -nodefaults -m 1024 -machine virt -cpu max -accel tcg \
    -kernel "$out/arch/arm64/boot/Image.gz" -nographic -serial stdio \
    -append 'kunit.enable=1 console=ttyAMA0 kunit_shutdown=reboot' \
    -no-reboot | tee "$out/kunit.log"
grep 'thunderbolt: pass:51 fail:0 skip:0 total:51' "$out/kunit.log"
```

A second build checks the module configuration. The clock interface is
intentionally absent from this configuration.

```bash
mod=$(mktemp -d)
cp "$out/.config" "$mod/.config"
scripts/config --file "$mod/.config" -m PHY_APPLE_CIO4 -m USB4 \
    -m USB4_APPLE_SOC -d USB4_KUNIT_TEST -d KUNIT
make ARCH=arm64 O="$mod" olddefconfig
make ARCH=arm64 O="$mod" -j8 vmlinux modules
```

All 51 tests passed with the virt machine and with two variants that
added apple,j614c or apple,j614a to the root compatible list. These
variants only change machine identification. Built-in and module
builds passed with the RTKit prerequisites above. The module build
omits the experimental clock interface.

The source tests simulate a delayed reply during reuse of the same
input and verify that the replacement can still finish once. They
also exercise rate changes and duplicate requests. The virt run
passed with KASAN and lockdep enabled. Removing either the cookie
check or the rate check failed the corresponding test in isolation.

QEMU does not model CIO4, the physical DP clock, Thunderbolt traffic
or a monitor. A live test still needs direct and docked paths, unplug,
resume, image checks and simultaneous USB data transfer.
