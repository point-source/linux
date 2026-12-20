#!/bin/bash
# Ask GNOME to refresh its cached mode list on the already scanning LG.
# Run as root, after lg-rate.py hbr3. No mode selection or HPD cycle.
set -euo pipefail
cd "$(dirname "$(realpath "$0")")"
export PATH=/usr/bin:/usr/sbin
exec 9<lg-probe.py
flock -n 9
/usr/bin/python3 -I - <<'PY'
import runpy, time
r=runpy.run_path('lg-rate.py')
r['hwcheck']()
link=r['Link']()
check=r['check']
check(link.inspect()==0x10001 and link.live()[16]==0xab402334 and
      r['state']()==('connected','enabled'),'expected active HBR3')
cnt=r['g']['video_count']
a=cnt(link.dst)
time.sleep(.2)
check((cnt(link.dst)-a)&0xffffffff>800000 and link.live()[16]==0xab402334,
      'no sustained traffic')
r['write'](r['DRM']/'max_refresh',72)
r['write'](r['conn']/'status','detect')
PY
mkdir -p /run/udev/rules.d
rule=$(mktemp --suffix=.rules /run/udev/rules.d/99-lg-hotplug-XXXXXX)
cleanup() {
    rm -f "$rule"
    udevadm control --reload
    udevadm control --ping
    udevadm trigger --action=change --settle /sys/class/drm/card2
}
trap cleanup EXIT
echo 'ACTION=="change", SUBSYSTEM=="drm", KERNEL=="card2", ENV{HOTPLUG}="1"' > "$rule"
udevadm control --reload
udevadm control --ping
sleep .5
udevadm trigger --action=change --settle /sys/class/drm/card2
sleep 1
