"""Read the cached DCP mode tables for the external DRM connector."""
from pathlib import Path
import io

def decode(data):
    # Same tag layout as drivers/gpu/drm/apple/parser.c.
    stream = io.BytesIO(data)

    def take(size):
        value = stream.read(size)
        if len(value) != size:
            raise ValueError('truncated mode table')
        return value

    def item():
        take(-stream.tell() % 4)
        tag = int.from_bytes(take(4), 'little')
        kind, size = (tag >> 24) & 0x7f, tag & 0xffffff
        if kind == 1:
            return {item(): item() for _ in range(size)}
        if kind == 2:
            return [item() for _ in range(size)]
        if kind == 4:
            return int.from_bytes(take(8), 'little', signed=True)
        if kind == 9:
            return take(size).decode('utf-8')
        if kind == 10:
            return take(size)
        if kind == 11:
            return bool(size)
        raise ValueError('unknown tag type', kind)

    if take(4) != b'\xd3\x00\x00\x00':
        raise ValueError('unexpected mode table header')
    return item()

def tables():
    root = Path('/sys/kernel/debug/dri/2/HDMI-A-1')
    return [decode((root / name).read_bytes()) for name in ('ColorElements', 'TimingElements')]


def report(colors, timings):
    encodings = {0: 'RGB', 1: 'YCbCr420', 2: 'YCbCr444', 3: 'YCbCr422', 6: 'YCbCr422_DP'}
    real = [t for t in timings if not t['IsVirtual']]
    print(len(real), 'non-virtual timings of', len(timings))
    print('Virtual color IDs at 12 bpc:', sorted(
        c['ID'] for c in colors if c['IsVirtual'] and c.get('Depth') == 12))
    for t in real:
        h, v = t['HorizontalAttributes'], t['VerticalAttributes']
        hz = v.get('PreciseSyncRate', v['SyncRate']) / 65536
        unavailable = t.get('UnsafeColorElementIDs', [])
        formats = {}
        for c in t['ColorModes']:
            if c['IsVirtual'] or c['ID'] in unavailable:
                continue
            encoding = c['PixelEncoding']
            name = encodings.get(encoding, str(encoding))
            formats.setdefault(name, set()).add(c['Depth'])
        print(f"{t['ID']:2} {h['Active']}x{v['Active']} {hz:.3f} Hz",
              {k: sorted(v) for k, v in formats.items()},
              'DSC required for IDs', t.get('DSCRequiredColorElementIDs', []))


if __name__ == '__main__':
    report(*tables())
