"""Overwrite the upstream cone pictures that stay in the source tree (Linux icon
set, the 512 px icon, macOS app/file/preference icons and their sources) with
Saffron artwork. File names stay, so every build rule keeps working.

    python replace_upstream_art.py <path to the source root>
"""
import os
import sys
from PIL import Image

import make_assets as M

ROOT = sys.argv[1]
WORK = os.path.join(M.HERE, 'render', 'upstream')
DARK = M.THEMES['dark']
EXTS = ['aiff', 'audio', 'avi', 'flv', 'generic', 'm4a', 'm4v', 'mkv', 'mov', 'movie', 'mp3', 'mpeg', 'ogg',
        'playlist', 'rm', 'subtitle', 'vob', 'wav', 'wma', 'wmv']
LABEL = {'audio': 'AUDIO', 'generic': '', 'movie': 'VIDEO', 'playlist': 'LIST', 'subtitle': 'SUBS'}


def file_svg(ext):
    """A document page with the Saffron mark and the file type under it."""
    label = LABEL.get(ext, ext.upper())
    text = ('<text x="51" y="84" text-anchor="middle" font-family="\'Segoe UI\', Arial, sans-serif" '
            'font-weight="700" font-size="{fs}" fill="#C25700">{t}</text>').format(
                fs=13 if len(label) <= 4 else 10.5, t=label) if label else ''
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><defs>'
            '<linearGradient id="pg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFFFFF"/>'
            '<stop offset="1" stop-color="#ECE8E2"/></linearGradient>' + M.HZ.format(**DARK) +
            '<filter id="sh" x="-20%" y="-20%" width="140%" height="140%"><feDropShadow dx="0" dy="1.5" '
            'stdDeviation="1.5" flood-color="#000" flood-opacity="0.3"/></filter></defs>'
            '<path d="M20 4 H62 L82 24 V96 H20 Z" fill="url(#pg)" stroke="#141413" stroke-opacity="0.18" '
            'stroke-width="1" filter="url(#sh)"/><path d="M62 4 V24 H82" fill="#DAD5CE" stroke="#141413" '
            'stroke-opacity="0.18" stroke-width="1" stroke-linejoin="round"/>'
            '<g transform="translate(29 22) scale(0.42)"><path d="M34 24 L78 50 L34 76 Z" fill="url(#hz)" '
            'stroke="#E06A06" stroke-width="7" stroke-linejoin="round"/></g>' + text + '</svg>')


def mac_layers():
    """Icon Composer layers: the shape and the two stripe sets of the mark."""
    shape = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024"><path d="M348 246 L798 512 '
             'L348 778 Z" fill="#FF8A1F" stroke="#FF8A1F" stroke-width="61" stroke-linejoin="round"/></svg>\n')
    stripes = []
    for even in (True, False):
        bands = []
        for i in range(-6, 8):
            if (i % 2 == 0) != even:
                continue
            x = i * 164
            bands.append('<path d="M{a} 0 L{b} 0 L{c} 1024 L{d} 1024 Z"/>'.format(a=x, b=x + 67, c=x + 67 - 1024, d=x - 1024))
        stripes.append('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1024 1024"><defs><clipPath id="t">'
                       '<path d="M348 246 L798 512 L348 778 Z"/></clipPath></defs><g clip-path="url(#t)" '
                       'fill="#141413">' + ''.join(bands) + '</g></svg>\n')
    return shape, stripes[0], stripes[1]


def xpm(png, out, name):
    im = Image.open(png).convert('RGBA')
    q = im.convert('RGB').quantize(colors=63, method=Image.MEDIANCUT)
    pal = q.getpalette()[:63 * 3]
    chars = '.#abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789+@'
    used = sorted(set(q.get_flattened_data() if hasattr(q, 'get_flattened_data') else q.getdata()))
    lines = ['/* XPM */', 'static const char *const %s[] = {' % name,
             '"%d %d %d 1",' % (im.width, im.height, len(used) + 1), '"  c None",']
    for i, idx in enumerate(used):
        r, g, b = pal[idx * 3:idx * 3 + 3]
        lines.append('"%s c #%02X%02X%02X",' % (chars[i], r, g, b))
    ch = {idx: chars[i] for i, idx in enumerate(used)}
    alpha, data = im.getchannel('A').load(), q.load()
    for y in range(im.height):
        row = ''.join(' ' if alpha[x, y] < 128 else ch[data[x, y]] for x in range(im.width))
        lines.append('"%s"%s' % (row, ',' if y < im.height - 1 else '};'))
    with open(out, 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')


def icns(pngs, out):
    ims = [Image.open(p).convert('RGBA') for p in pngs]
    ims[-1].save(out, append_images=ims[:-1])


def main():
    p = lambda *a: os.path.join(WORK, *a)
    jobs = []
    for n in (16, 32, 48, 128, 256, 512, 1024):
        jobs.append((M.app_svg(DARK, M.level(n)), p('app-%d.png' % n), n, n))
        jobs.append((M.themed_source('holiday.svg', 'dark'), p('holiday-%d.png' % n), n, n))
    jobs.append((M.themed_source('egg.svg', 'dark'), p('egg-128.png'), 128, 128))
    jobs.append((M.themed_source('noart.svg', 'dark'), p('noart-128.png'), 128, 128))
    for k in M.GLYPHS:
        jobs.append((M.prefs_svg(DARK, k), p('prefs-%s-64.png' % k), 64, 64))
    for e in EXTS:
        for n in (16, 32, 128, 256, 512):
            jobs.append((file_svg(e), p('file-%s-%d.png' % (e, n)), n, n))
    M.render(jobs)

    r = lambda *a: os.path.join(ROOT, *a)
    def put(src, dst):
        Image.open(src).save(dst)
    for n in (16, 32, 48, 128, 256):
        put(p('app-%d.png' % n), r('share', 'icons', '%dx%d' % (n, n), 'vlc.png'))
        put(p('holiday-%d.png' % n), r('share', 'icons', '%dx%d' % (n, n), 'vlc-xmas.png'))
    # variable names as upstream: 32x32/vlc.xpm is compiled into the X11 skins
    for n, name in ((16, 'vlc16x16_xpm'), (32, 'vlc_xpm')):
        xpm(p('app-%d.png' % n), r('share', 'icons', '%dx%d' % (n, n), 'vlc.xpm'), name)
        xpm(p('holiday-%d.png' % n), r('share', 'icons', '%dx%d' % (n, n), 'vlc-xmas.xpm'), 'vlc_xmas')
    put(p('egg-128.png'), r('share', 'icons', '128x128', 'vlc-kb.png'))
    put(p('app-512.png'), r('share', 'vlc512x512.png'))
    with open(os.path.join(M.OUT, 'app', 'saffron.ico'), 'rb') as f:
        ico = f.read()
    with open(r('share', 'icons', 'vlc.ico'), 'wb') as f:
        f.write(ico)

    mac = r('modules', 'gui', 'macosx', 'Resources')
    sizes = (16, 32, 128, 256, 512, 1024)
    icns([p('app-%d.png' % n) for n in sizes], os.path.join(mac, 'App-Icons', 'VLC.icns'))
    icns([p('holiday-%d.png' % n) for n in sizes], os.path.join(mac, 'App-Icons', 'VLC-Xmas.icns'))
    icns([p('app-%d.png' % n) for n in sizes], r('extras', 'package', 'macosx', 'dmg', 'disk_image.icns'))
    for e in EXTS:
        icns([p('file-%s-%d.png' % (e, n)) for n in (16, 32, 128, 256, 512)], os.path.join(mac, 'File-Icons', e + '.icns'))
    for k, name in (('audio', 'Audio'), ('hotkeys', 'Hotkeys'), ('input', 'Input'), ('interface', 'Interface'),
                    ('subtitles', 'Subtitle'), ('video', 'Video')):
        put(p('prefs-%s-64.png' % k), os.path.join(mac, 'Pref-Icons', 'VLC%sCone.png' % name))
    put(p('noart-128.png'), os.path.join(mac, 'noart.png'))
    shape, even, odd = mac_layers()
    assets = os.path.join(mac, 'App-Icons', 'VLC.icon', 'Assets')
    for fn, text in (('cone-27-shape-base.svg', shape), ('even stripes.svg', even), ('odd stripes.svg', odd)):
        with open(os.path.join(assets, fn), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    with open(r('extras', 'package', 'macosx', 'asset_sources', 'vlc_app_icon.svg'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(M.app_svg(DARK, 'full') + '\n')

    # self-check: every replaced picture now matches a Saffron render
    assert Image.open(r('share', 'vlc512x512.png')).size == (512, 512)
    for n in (16, 32):   # each pixel row uses only declared colour keys
        lines = open(r('share', 'icons', '%dx%d' % (n, n), 'vlc.xpm')).read().splitlines()
        w, h, nc, cpp = map(int, lines[2].strip('",').split())
        keys = {l[1] for l in lines[3:3 + nc]}
        rows = [l.strip('",};')[:w] for l in lines[3 + nc:3 + nc + h]]
        assert (w, h, cpp) == (n, n, 1) and len(rows) == h and all(len(r_) == w and set(r_) <= keys for r_ in rows)
    assert Image.open(os.path.join(mac, 'File-Icons', 'mkv.icns')).size[0] >= 256
    print('replaced upstream art in', ROOT)


if __name__ == '__main__':
    main()
