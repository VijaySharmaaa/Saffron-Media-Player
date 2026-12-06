"""Saffron media player: every brand picture VLC ships on Windows, redrawn on
the Saffron mark, in a dark and a light version.

All artwork is vector (SVG, editable in Figma) rendered by Chromium through
render.js. Hand-drawn sources live in svg/ (holiday, egg, noart, installer,
dark); the app icon, the in-app mark and the Preferences icons are generated
here from one set of shapes. Light versions use THEMES['light'].

Output in ./assets/:
  app/saffron.ico                     program, shortcuts, file types (OS icon: dark tile, reads on light and dark taskbars)
  <theme>/app/saffron-<n>.png         in-app logo: idle player, empty library, About, title bar, tray menu...
  <theme>/holiday/saffron-holiday-<n>.png, <theme>/egg/saffron-egg-<n>.png
  <theme>/noart/saffron-noart-<n>.png  no-cover placeholder
  <theme>/prefs/prefs-<section>-<64|128>.png Simple Preferences sections
  <theme>/ui/saffron-mark.svg          flat mark, no tile
  installer/saffron-branding.bmp      NSIS side picture (the installer has no theme), 100%;
  installer/saffron-branding-<pct>.bmp the same at 125-300% (see INSTALLER_SIZES)
  <theme>/ui/saffron-mark-<n>.png      the flat mark at the title bar's sizes
  web/favicon.ico, web/saffron-144-<theme>.png (shown at 48 CSS px, by prefers-color-scheme)
  preview.png                         both themes side by side
  holiday/..., <theme>/ui/santa-<n>.png  the holiday season's pictures: see holiday_assets.py
"""
import json
import os
import shutil
import subprocess
import tempfile
from PIL import Image

import holiday_assets

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'assets')
WORK = os.path.join(HERE, 'render', 'gen')

THEMES = {
    'dark': dict(tile0='#262423', tile1='#141312', edge='#FFFFFF', edgeA='0.07', saf='#FF8A1F', ink='#141413',
                 stroke='#FF8A1F', glyph='#FF8A1F', bg='#121110'),
    # light: paper tile, a deeper saffron for edges and glyphs so they keep 3:1 on paper
    'light': dict(tile0='#FDFCFA', tile1='#ECE8E2', edge='#141413', edgeA='0.12', saf='#FF8A1F', ink='#141413',
                  stroke='#E06A06', glyph='#C25700', bg='#F6F4F1'),
}

# the hand-drawn sources are dark; their light versions swap these colours
RIM_LIGHT = ('stroke="#FFFFFF" stroke-opacity="0.07"/>', 'stroke="#141413" stroke-opacity="0.12"/>')   # the app tile's edge
LIGHT_SWAPS = {
    'holiday.svg': [('#22201F', '#FDFCFA'), ('#121110', '#ECE8E2'),
                    ('fill="url(#snow)"/>', 'fill="url(#snow)" stroke="#C3CED9" stroke-width="0.6"/>'),
                    ('stop-color="#D6DFE8"', 'stop-color="#CBD6E1"'),
                    ('<g fill="#FFFFFF">\n      <circle cx="74"', '<g fill="#A9BACB">\n      <circle cx="74"'),
                    ('<g id="flake" stroke="#FFFFFF"', '<g id="flake" stroke="#93A8BE"'),
                    ('stroke="#FF8A1F" stroke-width="6"', 'stroke="#E06A06" stroke-width="6"'),
                    RIM_LIGHT],
    'egg.svg': [('#22201F', '#FDFCFA'), ('#121110', '#ECE8E2'),
                ('stroke="#FFC400" stroke-width="6"', 'stroke="#E0A800" stroke-width="6"'), RIM_LIGHT],
    'noart.svg': [('#2A2826', '#FDFCFA'), ('#171615', '#ECE8E2'),
                  ('stroke="#FFFFFF" stroke-opacity="0.06"/>', 'stroke="#141413" stroke-opacity="0.12"/>')],
}

HZ = ('<pattern id="hz" width="16" height="16" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">'
      '<rect width="16" height="16" fill="{saf}"/><rect width="6.5" height="16" fill="{ink}"/></pattern>')


# The installer's side picture control is 109 x 193 dialog units; its pixels follow the dialog
# font's base units at the system DPI (MS Shell Dlg 8 pt = Microsoft Sans Serif: 6x13 at 100%,
# 8x16 at 125%, 9x20 at 150%...). A render per scale lets MUI's stretch-to-fit copy it 1:1.
INSTALLER_SIZES = {125: (218, 386), 150: (245, 483), 175: (300, 579), 200: (327, 603),
                   250: (436, 748), 300: (518, 893)}


def tile(t, rx=22):
    defs = ('<linearGradient id="tg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{tile0}"/>'
            '<stop offset="1" stop-color="{tile1}"/></linearGradient>').format(**t)
    body = ('<rect width="100" height="100" rx="{rx}" fill="url(#tg)"/>'
            '<rect x="0.5" y="0.5" width="99" height="99" rx="{rx2}" fill="none" stroke="{edge}" stroke-opacity="{edgeA}"/>'
            ).format(rx=rx, rx2=rx - 0.5, **t)
    return defs, body


def app_svg(t, level):
    """The app icon; level full (stripes), one (one stripe, 24-32 px) or solid (16-20 px)."""
    defs, body = tile(t)
    defs += HZ.format(**t)
    if level == 'solid':
        mark = '<path d="M30 20 L82 50 L30 80 Z" fill="{stroke}" stroke="{stroke}" stroke-width="4" stroke-linejoin="round"/>'
    elif level == 'one':
        mark = ('<path d="M34 24 L78 50 L34 76 Z" fill="{stroke}" stroke="{stroke}" stroke-width="7" stroke-linejoin="round"/>'
                '<path d="M34 45 L53 34 L59 38 L34 55 Z" fill="{ink}"/>')
    else:
        mark = '<path d="M34 24 L78 50 L34 76 Z" fill="url(#hz)" stroke="{stroke}" stroke-width="6" stroke-linejoin="round"/>'
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><defs>' + defs + '</defs>' + body
            + mark.format(**t) + '</svg>')


def mark_svg(t, level='full'):
    """The flat mark, no tile; level as in app_svg: one stripe, then none, at small sizes."""
    mark = ('<path d="M24 12 L90 50 L24 88 Z" fill="{fill}" stroke="{stroke}" stroke-width="8" '
            'stroke-linejoin="round"/>').format(fill='url(#hz)' if level == 'full' else t['stroke'], stroke=t['stroke'])
    if level == 'one':
        mark += '<path d="M24 42.7 L52.5 26.6 L61.5 32.5 L24 57.3 Z" fill="{ink}"/>'.format(**t)
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100" width="64" height="64"><defs>'
            + HZ.format(**t) + '</defs>' + mark + '</svg>\n')


GLYPHS = {
    'interface': '<rect x="16" y="14" width="68" height="56" rx="7"/><path d="M16 28H84M37 28V70"/>'
                 '<path d="M46 43H75M46 56H75" stroke-width="4"/><circle cx="64" cy="43" r="5" fill="{g}" stroke="none"/>'
                 '<circle cx="52" cy="56" r="5" fill="{g}" stroke="none"/>',
    'audio': '<path d="M16 32H30L48 16V72L30 56H16Z" fill="{g}" stroke-linejoin="round" stroke-width="3"/>'
             '<path d="M56 34.8A12 12 0 0 1 56 53.2M63.4 26.5A24 24 0 0 1 63.4 61.5"/>',
    'video': '<rect x="14" y="14" width="72" height="48" rx="7"/><path d="M50 62V72M36 74H64"/>'
             '<path d="M42 27L62 38L42 49Z" fill="{g}" stroke-width="3" stroke-linejoin="round"/>',
    'subtitles': '<rect x="14" y="14" width="72" height="58" rx="7"/><path d="M28 48H72M36 60H64"/>',
    'input': '<rect x="30" y="22" width="40" height="40" rx="5"/><rect x="41" y="33" width="18" height="18" rx="2" fill="{g}" stroke="none"/>'
             '<path d="M38 12V20M48 12V20M58 12V20M38 64V72M48 64V72M58 64V72M20 32H28M20 42H28M20 52H28M72 32H80M72 42H80M72 52H80" stroke-width="4"/>',
    'hotkeys': '<rect x="12" y="20" width="76" height="48" rx="7"/>'
               '<g fill="{g}" stroke="none"><rect x="22" y="32" width="7" height="6" rx="1.5"/><rect x="34" y="32" width="7" height="6" rx="1.5"/>'
               '<rect x="46" y="32" width="7" height="6" rx="1.5"/><rect x="58" y="32" width="7" height="6" rx="1.5"/>'
               '<rect x="70" y="32" width="7" height="6" rx="1.5"/><rect x="28" y="43" width="7" height="6" rx="1.5"/>'
               '<rect x="40" y="43" width="7" height="6" rx="1.5"/><rect x="52" y="43" width="7" height="6" rx="1.5"/>'
               '<rect x="64" y="43" width="7" height="6" rx="1.5"/></g><path d="M32 57H68" stroke-width="5"/>',
}


def prefs_svg(t, kind):
    defs, body = tile(t)
    defs += ('<clipPath id="tc"><rect width="100" height="100" rx="22"/></clipPath>'
             '<pattern id="tape" width="12" height="12" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">'
             '<rect width="12" height="12" fill="{saf}"/><rect width="5" height="12" fill="{ink}"/></pattern>').format(**t)
    band = '<g clip-path="url(#tc)"><rect y="84" width="100" height="16" fill="url(#tape)"/></g>'
    glyph = ('<g fill="none" stroke="{g}" stroke-width="6" stroke-linecap="round" stroke-linejoin="round">'
             + GLYPHS[kind] + '</g>').replace('{g}', t['glyph'])
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><defs>' + defs + '</defs>'
            + body + band + glyph + '</svg>')


def themed_source(name, theme):
    text = open(os.path.join(HERE, 'svg', name), encoding='utf-8').read()
    if theme == 'light':
        for a, b in LIGHT_SWAPS[name]:
            assert a in text, (name, a)
            text = text.replace(a, b)
    return text


def render(jobs):
    """jobs: [(svg text, out path, w, h)], rendered in one Chromium session."""
    shutil.rmtree(WORK, ignore_errors=True)
    os.makedirs(WORK)
    spec = []
    for i, (svg, out, w, h) in enumerate(jobs):
        src = os.path.join(WORK, 'job%03d.svg' % i)
        with open(src, 'w', encoding='utf-8') as f:
            f.write(svg)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        spec.append({'svg': src, 'out': out, 'w': w, 'h': h})
    with tempfile.NamedTemporaryFile('w', suffix='.json', delete=False) as f:
        json.dump(spec, f)
    try:
        subprocess.run(['node', os.path.join(HERE, 'render.js'), f.name], check=True)
    finally:
        os.remove(f.name)


def level(n):
    # the owner's choice (2026-12-04): the same striped mark at every size, 16 px included
    return 'full'


def main():
    ico_sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    app_sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256, 512]   # 20, 40: Windows' small and big icon at 125%
    mark_sizes = [18, 22, 23, 27, 32, 36]   # title bar: the TitleCone token (18) at 100, 125, 150, 175, 200%
    kinds = list(GLYPHS)
    p = lambda *parts: os.path.join(OUT, *parts)
    shutil.rmtree(OUT, ignore_errors=True)
    tmp_ico = os.path.join(WORK + '-ico')
    jobs = []
    for n in ico_sizes:   # OS icon: dark tile
        jobs.append((app_svg(THEMES['dark'], level(n)), os.path.join(tmp_ico, '%d.png' % n), n, n))
    for th, t in THEMES.items():
        for n in app_sizes:
            jobs.append((app_svg(t, level(n)), p(th, 'app', 'saffron-%d.png' % n), n, n))
        # below 40 px the holiday art is noise: Theme::appIcon uses the plain app icon there
        for n in (40, 48, 128, 256):
            jobs.append((themed_source('holiday.svg', th), p(th, 'holiday', 'saffron-holiday-%d.png' % n), n, n))
        for n in (128, 256):   # 256: the idle art from 125% up
            jobs.append((themed_source('egg.svg', th), p(th, 'egg', 'saffron-egg-%d.png' % n), n, n))
        for n in (64, 128, 256):
            jobs.append((themed_source('noart.svg', th), p(th, 'noart', 'saffron-noart-%d.png' % n), n, n))
        for k in kinds:
            for n in (64, 128):
                jobs.append((prefs_svg(t, k), p(th, 'prefs', 'prefs-%s-%d.png' % (k, n)), n, n))
        for n in mark_sizes:
            jobs.append((mark_svg(t, level(n)), p(th, 'ui', 'saffron-mark-%d.png' % n), n, n))
    # the web remote's logo, chosen by prefers-color-scheme; 3x for high-DPI screens (shown at 48 CSS px)
    for th, t in THEMES.items():
        jobs.append((app_svg(t, 'full'), p('web', 'saffron-144-%s.png' % th), 144, 144))
    inst = open(os.path.join(HERE, 'svg', 'installer.svg'), encoding='utf-8').read()
    jobs.append((inst, p('installer', 'saffron-branding.png'), 164, 314))
    for pct, (w, h) in INSTALLER_SIZES.items():
        jobs.append((inst, p('installer', 'saffron-branding-%d.png' % pct), w, h))
    jobs += holiday_assets.jobs(OUT)
    render(jobs)

    for th, t in THEMES.items():
        os.makedirs(p(th, 'ui'), exist_ok=True)
        with open(p(th, 'ui', 'saffron-mark.svg'), 'w', encoding='utf-8') as f:
            f.write(mark_svg(t))
    icos = [Image.open(os.path.join(tmp_ico, '%d.png' % n)).convert('RGBA') for n in ico_sizes]
    os.makedirs(p('app'), exist_ok=True)
    icos[-1].save(p('app', 'saffron.ico'), sizes=[(n, n) for n in ico_sizes], append_images=icos[:-1])
    icos[5].save(p('web', 'favicon.ico'), sizes=[(16, 16), (32, 32), (48, 48)], append_images=[icos[0], icos[3]])
    shutil.rmtree(tmp_ico)
    Image.open(p('installer', 'saffron-branding.png')).convert('RGB').save(p('installer', 'saffron-branding.bmp'))
    for pct in INSTALLER_SIZES:
        png = p('installer', 'saffron-branding-%d.png' % pct)
        Image.open(png).convert('RGB').save(png[:-4] + '.bmp')
        os.remove(png)

    # preview: dark row on a dark band, light row on a light band
    sheet = Image.new('RGBA', (1240, 520), (238, 235, 230, 255))
    for row, th in enumerate(THEMES):
        y0 = 20 + row * 250
        sheet.paste(Image.new('RGBA', (1060, 230), THEMES[th]['bg']), (20, y0))
        x = 40
        for name in ('app/saffron-128.png', 'holiday/saffron-holiday-128.png', 'egg/saffron-egg-128.png',
                     'noart/saffron-noart-128.png'):
            im = Image.open(p(th, *name.split('/'))).convert('RGBA')
            sheet.paste(im, (x, y0 + 20), im)
            x += 148
        for i, k in enumerate(kinds):
            im = Image.open(p(th, 'prefs', 'prefs-%s-64.png' % k)).convert('RGBA')
            sheet.paste(im, (x + (i % 3) * 76, y0 + 20 + (i // 3) * 76), im)
        for j, n in enumerate((16, 32, 48)):
            im = Image.open(p(th, 'app', 'saffron-%d.png' % n)).convert('RGBA')
            sheet.paste(im, (x + 250 + j * 60, y0 + 70), im)
    inst = Image.open(p('installer', 'saffron-branding.png')).convert('RGBA')
    sheet.paste(inst, (1090, 20), inst)
    sheet.save(p('preview.png'))

    # self-check
    back = Image.open(p('app', 'saffron.ico'))
    assert {(n, n) for n in ico_sizes} <= set(back.info['sizes'])
    for th in THEMES:
        for k in kinds:
            assert os.path.exists(p(th, 'prefs', 'prefs-%s-64.png' % k))
    print('ok:', sum(len(fs) for _, _, fs in os.walk(OUT)), 'files')


if __name__ == '__main__':
    main()
