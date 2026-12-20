"""Verify a temporary GNOME BT.2100 switch on the active 72 Hz lab layout."""
from gi.repository import Gio, GLib
from pathlib import Path
import runpy
import sys
import time

proxy = runpy.run_path(str(Path(__file__).with_name('lg-mode.py')))['proxy']


def config():
    serial, monitors, layout, options = proxy.GetCurrentState()
    current = {}
    for spec, modes, props in monitors:
        for mode, width, height, hz, _, scales, flags in modes:
            if flags.get('is-current'):
                current[spec[0]] = (mode, width, height, hz, props)
    if set(current) != {'eDP-1', 'HDMI-1'} or len(layout) != 2 or options.get('layout-mode') != 1:
        raise SystemExit('unexpected desktop layout')
    mode, width, height, hz, props = current['HDMI-1']
    if (width, height) != (5120, 2160) or abs(hz - 72) > .1:
        raise SystemExit('need the active LG at 72 Hz')
    print(mode, 'color mode', props['color-mode'], 'available', props['supported-color-modes'])
    return serial, current, layout, props


def change(action):
    serial, current, layout, props = config()
    if action == 'status':
        return
    target = {'hdr': 1, 'sdr': 0, 'verify': props['color-mode']}[action]
    if target not in props['supported-color-modes']:
        raise SystemExit('color mode unavailable')
    outputs = []
    for x, y, scale, transform, primary, specs, _ in layout:
        if len(specs) != 1:
            raise SystemExit('unexpected mirror setup')
        port = specs[0][0]
        color = target if port == 'HDMI-1' else current[port][4]['color-mode']
        monitor = (port, current[port][0], {'color-mode': GLib.Variant('u', color)})
        outputs.append((x, y, scale, transform, primary, [monitor]))
    for method in (0, 1):
        if method == 1 and (action == 'verify' or target == props['color-mode']):
            return
        args = GLib.Variant('(uua(iiduba(ssa{sv}))a{sv})', (serial, method, outputs, {}))
        proxy.call_sync('ApplyMonitorsConfig', args, Gio.DBusCallFlags.NONE, 8000, None)
        print('verified' if method == 0 else 'requested temporary color mode', target)
    time.sleep(1)
    if config()[3]['color-mode'] != target:
        raise SystemExit('GNOME did not retain the requested mode')


if __name__ == '__main__':
    change(*sys.argv[1:])
