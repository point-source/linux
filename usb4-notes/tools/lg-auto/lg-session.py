"""Apply one temporary, verified GNOME layout per LG connection or wake."""
from gi.repository import Gio, GLib
from pathlib import Path
import sys
import time

ready = Path('/run/lg-tunnel/ready')
api = 'org.gnome.Mutter.DisplayConfig'


def layout(monitors, screens, props):
    modes = {}
    colors = {}
    choices = []
    for spec, available, detail in monitors:
        port = spec[0]
        if port == 'HDMI-1':
            if tuple(spec[1:3]) != ('GSM', 'LG ULTRAWIDE') or 1 not in detail['supported-color-modes']:
                raise ValueError('waiting for LG PQ')
            choices = [m[0] for m in available if m[1:3] == (5120, 2160)
                       and abs(m[3] - 72) < .1 and 1.25 in m[5]]
        for m in available:
            if m[6].get('is-current'):
                modes[port] = m[0]
                colors[port] = detail['color-mode']
    if (set(modes) != {'eDP-1', 'HDMI-1'} or len(screens) != 2 or len(choices) != 1
            or props.get('layout-mode') != 1):
        raise ValueError('waiting for active extended desktop and 72 Hz')
    target = []
    for x, y, scale, transform, primary, specs, _ in screens:
        if len(specs) != 1 or transform:
            raise ValueError('mirror or rotated desktop')
        port = specs[0][0]
        if port == 'eDP-1':
            if not primary or (x, y, scale) != (0, 0, 2.) or not modes[port].startswith('3024x1890@'):
                raise ValueError('unexpected primary geometry')
            mode, color = modes[port], colors[port]
        else:
            if primary or (x, y) != (1512, 0):
                raise ValueError('unexpected external geometry')
            scale, mode, color = 1.25, choices[0], 1
        target.append((x, y, scale, transform, primary,
                       [(port, mode, {'color-mode': GLib.Variant('u', color)})]))
    current = modes['HDMI-1'] == choices[0] and colors['HDMI-1'] == 1
    return current, target


def configure(proxy, token, verify_only=False):
    serial, monitors, screens, props = proxy.GetCurrentState()
    current, target = layout(monitors, screens, props)
    if current and not verify_only:
        return True
    for method in (0, 1):
        if method and verify_only:
            return current
        if not verify_only and ready.read_text() != token:
            raise ValueError('generation changed')
        args = GLib.Variant('(uua(iiduba(ssa{sv}))a{sv})', (serial, method, target, {}))
        proxy.call_sync('ApplyMonitorsConfig', args, Gio.DBusCallFlags.NONE, 8000, None)
    return False


def main():
    proxy = Gio.DBusProxy.new_for_bus_sync(Gio.BusType.SESSION, 0, None, api,
                                           '/org/gnome/Mutter/DisplayConfig', api, None)
    if sys.argv[1:] == ['check']:
        print('GNOME layout verified, already active', configure(proxy, None, True))
        return
    done = None
    while True:
        time.sleep(1)
        if not ready.exists():
            continue
        try:
            token = ready.read_text()
        except OSError:
            continue
        if done == token:
            continue
        done = token
        submitted = False
        for attempt in range(25):
            try:
                if ready.read_text() != token:
                    break
                if submitted:
                    ok = layout(*proxy.GetCurrentState()[1:])[0]
                else:
                    ok = configure(proxy, token)
                    submitted = not ok
                if ok:
                    print('GNOME confirms LG 5120x2160 at 72 Hz, BT.2100')
                    break
                if attempt == 24:
                    print('Requested LG layout did not persist')
            except (GLib.Error, KeyError, ValueError, OSError) as exc:
                if attempt == 24:
                    print('Leaving session unchanged', exc)
            time.sleep(1)


if __name__ == '__main__':
    main()
