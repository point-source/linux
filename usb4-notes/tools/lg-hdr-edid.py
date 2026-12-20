"""Build a temporary, serial-free capability description for the j614c LG test.
No writes unless explicitly requested with 'apply' or 'reset' on the lab kernel.
"""
from pathlib import Path
import math
import runpy
import sys

base = Path('/sys/kernel/debug/dri/2/HDMI-A-1')
connector = Path('/sys/class/drm/card2-HDMI-A-1')
local = Path(__file__).resolve().parent


def require(test, reason):
    if not test:
        raise RuntimeError(reason)


def block(data):
    require(len(data) == 128 and data[-1] == 0, 'bad EDID block')
    data[-1] = (-sum(data)) & 255
    return bytes(data)


def build(attrs, timings):
    product = attrs['ProductAttributes']
    require(product['ManufacturerID'] == 'GSM' and product['ProductID'] == 40577
            and product['ProductName'] == 'LG ULTRAWIDE', 'unexpected display')
    require(all(attrs[k] for k in ('SupportsPQEOTF', 'SupportsBT2020RGB',
                                   'SupportsHDRStaticMetadataType1')), 'missing HDR10')
    real = [t for t in timings if not t['IsVirtual']]
    def supports(t):
        bad = t['UnsafeColorElementIDs'] + t['DSCRequiredColorElementIDs']
        return any(not c['IsVirtual'] and c['ID'] not in bad and
                   (c['Depth'], c['EOTF'], c['Colorimetry'], c['DynamicRange'],
                    c['PixelEncoding']) == (10, 2, 9, 0, 0) and
                   'CEA-861:Type1' in c.get('HDRStaticMetadataTypes', [])
                   for c in t['ColorModes'])
    require(any(t['HorizontalAttributes']['Active'] == 5120 and
                t['VerticalAttributes']['Active'] == 2160 and
                round(t['VerticalAttributes']['SyncRate'] / 65536) == 72 and
                supports(t) for t in real), 'no real full-range PQ mode at 72 Hz')
    require(any(t['HorizontalAttributes']['Active'] == 1920 and
                t['VerticalAttributes']['Active'] == 1080 and
                t['HorizontalAttributes']['Total'] == 2200 and
                t['VerticalAttributes']['Total'] == 1125 and
                t['VerticalAttributes']['PreciseSyncRate'] == 60 << 16
                for t in real), 'missing 1080p descriptor timing')
    w, h = attrs['MaxHorizontalImageSize'], attrs['MaxVerticalImageSize']
    require((w, h) == (93, 39), 'unexpected dimensions')
    e = bytearray(128)
    e[:8] = bytes.fromhex('00ffffffffffff00')
    e[8:10] = product['LegacyManufacturerID'].to_bytes(2, 'big')
    e[10:12] = product['ProductID'].to_bytes(2, 'little')
    e[17:25] = bytes([product['YearOfManufacture'] - 1990, 1, 4, 0xb5, w, h,
                      round(attrs['DefaultWhitePoint']['Gamma'] * 100 / 65536) - 100, 2])
    points = [attrs['Chromaticity'][k] for k in ('Red', 'Green', 'Blue')]
    points.append(attrs['DefaultWhitePoint'])
    values = [p[k] >> 6 for p in points for k in ('X', 'Y')]
    for i, v in enumerate(values):
        e[25+i//4] |= (v & 3) << (6-2*(i%4))
        e[27+i] = v >> 2
    e[38:54] = b'\x01' * 16
    # Legacy 18-byte descriptors cannot encode 5120 pixels. DCP supplies
    # the real mode list. Use the sink's 1080p60 fallback in the base block.
    e[54:72] = bytes.fromhex('023a801871382d40582c4500a2863100001e')
    e[72:90] = b'\0\0\0\xfc\0LG ULTRAWIDE\n'
    e[90:126] = (b'\0\0\0\x10' + bytes(14)) * 2
    e[126] = 1
    cta = bytearray(128)
    # CTA extended colorimetry, BT.2020 RGB. PQ, SDR and static type 1.
    lum = {k: v / 65536 for k, v in attrs['Luminance'].items()}
    def encode(nits):
        return round(32 * math.log2(nits / 50))
    codes = [encode(lum['Max']), encode(lum['MaxFrameAverage']),
             round(255 * math.sqrt(100 * lum['Min'] / lum['Max']))]
    cta[:4] = bytes([2, 3, 15, 0])
    cta[4:8] = bytes([0xe3, 5, 0x80, 0])
    cta[8:15] = bytes([0xe6, 6, 5, 1, *codes])
    return block(e) + block(cta)


def main(action):
    require(action in ('check', 'apply', 'reset'), 'use check, apply or reset')
    g = runpy.run_path(str(local / 'lg-colors.py'))
    attrs = g['decode']((base / 'DisplayAttributes').read_bytes())
    data = build(attrs, g['tables']()[1])
    require(sum(data[:128]) % 256 == sum(data[128:]) % 256 == 0, 'checksum')
    print('LG capabilities confirmed, 256-byte test description, luminance codes',
          list(data[140:143]), flush=True)
    if action == 'check':
        return
    require(Path('/sys/module/appledrm/parameters/hdr10_test').read_text().strip() == 'Y',
            'HDR test kernel required')
    require((connector / 'enabled').read_text().strip() == 'enabled', 'inactive display')
    require((connector / 'status').read_text().strip() == 'connected', 'no display')
    prev = (connector / 'edid').read_bytes()
    if action == 'apply':
        require(not prev, 'refusing to replace an EDID')
        target = data
    else:
        require(prev == data, 'not our override')
        target = b'reset'
    require((base / 'edid_override').write_bytes(target) == len(target), 'short write')
    (connector / 'status').write_text('detect\n')
    require((connector / 'edid').read_bytes() == (data if action == 'apply' else b''),
            'DRM did not report requested EDID')


if __name__ == '__main__':
    main(*sys.argv[1:])
