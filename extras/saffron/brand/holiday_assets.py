"""The holiday season's pictures, rendered by
make_assets.py's Chromium pipeline: Qt cannot draw SVG filters (feTurbulence...).

  holiday/snowman-{body,wave,sway}-<pct>.png  the design's snowman (svg/snowman.svg) in three
                                              layers: the arm (hWave) and the scarf's end
                                              (hSway) turn in the player
  holiday/pile-<pct>.png                      the deck's snow pile, a long strip (svg/pile-defs.svg)
  holiday/bauble-<px>.png                     the seek bar knob, by knob diameter in px
  <theme>/ui/santa-<n>.png                    Santa Claus, the title bar's icon in season

<pct>: the screen scale in percent (100..200). The player draws each picture from the
geometry written below; util/theme_tokens.hpp (RedesignTokens::Holiday) repeats it.
"""
import math
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
SCALES = (100, 125, 150, 175, 200)

# ---- snowman: viewBox 0 0 100 130 shown 44 px wide; the pictures add room for the arm,
# ---- the shadow (drop-shadow(0 2px 5px rgba(0,0,0,.35)) in the design) and the turns
SM_PAD_X, SM_PAD_Y, SM_VIEW_W, SM_VIEW_H = 20, 15, 140, 165
SM_PX_PER_100 = 44
SHADOW = ('<filter id="sh" x="-50%" y="-50%" width="200%" height="200%">'
          '<feDropShadow dx="0" dy="4.55" stdDeviation="5.7" flood-color="#000" flood-opacity="0.35"/></filter>')


def _group(svg, gid):
    i = svg.index('<g id="%s">' % gid)
    depth, j = 0, i
    for m in re.finditer(r'<g[ >]|</g>', svg[i:]):
        depth += 1 if m.group(0) != '</g>' else -1
        if depth == 0:
            j = i + m.end()
            break
    return svg[i:j], svg[:i] + svg[j:]


def snowman_layers():
    text = open(os.path.join(HERE, 'svg', 'snowman.svg'), encoding='utf-8').read()
    svg = text[text.index('<svg'):]
    defs = svg[svg.index('<defs>') + 6:svg.index('</defs>')] + SHADOW
    inner = svg[svg.index('</defs>') + 7:svg.rindex('</svg>')]
    wave, rest = _group(inner, 'hWave')
    sway, body = _group(rest, 'hSway')
    head = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="%g %g %g %g"><defs>'
            % (-SM_PAD_X, -SM_PAD_Y, SM_VIEW_W, SM_VIEW_H)) + defs + '</defs><g filter="url(#sh)">'
    return {name: head + part + '</g></svg>' for name, part in
            (('body', body), ('wave', wave), ('sway', sway))}


# ---- pile: the design's pile() and its #pG/#pB/#pF, one unit a px across and 30 units
# ---- in 26 px high, as in the design's 1200 px window; drawn along the deck's bottom
PILE_LEN, PILE_CAP, PILE_H, PILE_GLOW = 4000, 46, 26, 8
PILE_SEED, PILE_BACK_SEED = 23, 41


def rnd(i, s):
    x = math.sin(i * 12.9898 + s * 78.233) * 43758.5453
    return x - math.floor(x)


def pile_path(seed, lift, length=PILE_LEN, rim=False):
    """The design's pile(), a strip of any length. Changed: every lump ends at one height and
    the lump widths come from PILE_SEED for both layers, so the player can cut the strip at
    any lump's end (the player repeats these widths) and put the right cap there."""
    end = 18.5 + lift
    d = 'M0 %g Q18 %g %d %g' % (4 + lift, 12 + lift, PILE_CAP, end)
    x, i = PILE_CAP, 0
    while x < length - PILE_CAP:
        s = 40 + rnd(i, PILE_SEED) * 50
        nx = min(length - PILE_CAP, x + s)
        d += ' Q%.1f %.1f %.1f %g' % ((x + nx) / 2, 13 + lift + rnd(i, seed + 1) * 4, nx, end)
        x, i = nx, i + 1
    d += ' Q%d %g %d %g' % (length - 18, 12 + lift, length, 3 + lift)
    return d if rim else 'M0 30 V' + d[3:] + ' V30 Z'   # d is 'M0 <y> Q...'


def pile_svg():
    defs = open(os.path.join(HERE, 'svg', 'pile-defs.svg'), encoding='utf-8').read()
    defs = defs[defs.index('<linearGradient'):]
    glow_units = PILE_GLOW * 30 / PILE_H
    glow = ('<filter id="glow" x="-1%" y="-80%" width="102%" height="260%">'
            '<feDropShadow dx="0" dy="-2.3" stdDeviation="2.5 2.9" flood-color="rgb(190,210,245)" flood-opacity="0.18"/></filter>')
    front = pile_path(PILE_SEED, 2)
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 %g %d %g" preserveAspectRatio="none"><defs>'
            % (-glow_units, PILE_LEN, 30 + glow_units) + defs + glow + '</defs><g filter="url(#glow)">'
            '<g filter="url(#pF)"><path d="%s" fill="url(#pB)"/></g>'
            '<g filter="url(#pF)"><path d="%s" fill="url(#pG)"/><path d="%s" fill="none" stroke="#ffffff" '
            'stroke-width="1.3" opacity="0.9" vector-effect="non-scaling-stroke"/></g></g></svg>'
            % (pile_path(PILE_BACK_SEED, 0), front, pile_path(PILE_SEED, 2, rim=True)))


# ---- bauble: the sphere is 100 units across, centred at (50, 50) of a 220 x 220 view
BAUBLE_VIEW, BAUBLE_OX, BAUBLE_OY = 220, 60, 45
BAUBLE_SIZES = (14, 16, 18, 20, 21, 24, 25, 28, 32)   # knob 14 and 16 px (hover) at 100..200 %


def bauble_svg():
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="%d %d %d %d"><defs>'
            % (-BAUBLE_OX, -BAUBLE_OY, BAUBLE_VIEW, BAUBLE_VIEW) +
            # radial-gradient(circle at 35% 35%, #ff8a95, #d62839 55%, #8f1424): farthest corner
            '<radialGradient id="ball" cx="35" cy="35" r="92" gradientUnits="userSpaceOnUse">'
            '<stop offset="0" stop-color="#ff8a95"/><stop offset="0.55" stop-color="#d62839"/>'
            '<stop offset="1" stop-color="#8f1424"/></radialGradient>'
            '<linearGradient id="gold" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#9c7a2c"/>'
            '<stop offset="0.3" stop-color="#f6e3a1"/><stop offset="0.55" stop-color="#e9c46a"/>'
            '<stop offset="1" stop-color="#8a6a22"/></linearGradient>'
            # box-shadow 0 2px 8px rgba(214,40,57,.6) on an 18 px knob
            '<filter id="glow" x="-80%" y="-80%" width="260%" height="260%"><feDropShadow dx="0" dy="11" '
            'stdDeviation="22" flood-color="#d62839" flood-opacity="0.6"/></filter>'
            '<filter id="soft" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="3"/></filter>'
            '</defs>'
            '<circle cx="50" cy="50" r="50" fill="url(#ball)" filter="url(#glow)"/>'
            # the rim's reflection and the specular highlight
            '<path d="M14 66 A40 40 0 0 0 86 66" fill="none" stroke="#ffb3bb" stroke-opacity="0.35" stroke-width="4" filter="url(#soft)"/>'
            '<ellipse cx="33" cy="29" rx="15" ry="9" transform="rotate(-35 33 29)" fill="#fff" opacity="0.75" filter="url(#soft)"/>'
            '<ellipse cx="30" cy="26" rx="5.5" ry="3.5" transform="rotate(-35 30 26)" fill="#fff" opacity="0.95"/>'
            # the cap and its loop
            '<circle cx="50" cy="-27" r="7" fill="none" stroke="url(#gold)" stroke-width="4"/>'
            '<rect x="33" y="-21" width="34" height="24" rx="5" fill="url(#gold)"/>'
            '<path d="M38 -21V3M45 -21V3M55 -21V3M62 -21V3" stroke="#7a5a18" stroke-opacity="0.45" stroke-width="2"/>'
            '<rect x="33" y="-21" width="34" height="5" rx="2.5" fill="#fff5d2" opacity="0.6"/>'
            '</svg>')


# ---- Santa Claus: the title bar's icon in season (in place of the mark)
SANTA_SIZES = (18, 22, 23, 27, 32, 36)


def santa_svg(light):
    # on paper the white beard and fur need an edge
    edge = ' stroke="#141413" stroke-opacity="0.35" stroke-width="2"' if light else ''
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 100 100"><defs>'
            '<linearGradient id="hat" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#f0464b"/>'
            '<stop offset="1" stop-color="#a5161d"/></linearGradient>'
            '<radialGradient id="skin" cx="0.45" cy="0.4" r="0.7"><stop offset="0" stop-color="#ffdcc2"/>'
            '<stop offset="1" stop-color="#eaa982"/></radialGradient></defs>'
            # the hat, its tip falling to the right, the pompom
            '<path d="M18 36 C 22 14, 40 4, 60 6 C 76 8, 88 20, 90 40 L 80 42 C 76 30, 70 24, 64 22 '
            'C 70 28, 76 34, 80 40 Z" fill="url(#hat)"/>'
            '<circle cx="86" cy="46" r="9" fill="#ffffff"%s/>'
            # the face, cheeks and eyes
            '<ellipse cx="50" cy="52" rx="24" ry="20" fill="url(#skin)"/>'
            '<circle cx="35" cy="57" r="6" fill="#f2777a" opacity="0.75"/>'
            '<circle cx="65" cy="57" r="6" fill="#f2777a" opacity="0.75"/>'
            '<circle cx="41" cy="48" r="3.2" fill="#2a2320"/><circle cx="59" cy="48" r="3.2" fill="#2a2320"/>'
            # the beard, nose and moustache
            '<path d="M20 52 C 18 72, 30 94, 50 96 C 70 94, 82 72, 80 52 C 74 62, 66 66, 50 66 '
            'C 34 66, 26 62, 20 52 Z" fill="#ffffff"%s/>'
            '<circle cx="50" cy="58" r="5" fill="#e9837a"/>'
            '<path d="M50 63 C 44 58, 34 58, 28 66 C 36 70, 46 69, 50 65 C 54 69, 64 70, 72 66 '
            'C 66 58, 56 58, 50 63 Z" fill="#ffffff"%s/>'
            # the white brim of the hat, over the brow
            '<rect x="14" y="30" width="72" height="14" rx="7" fill="#ffffff"%s/>'
            '</svg>') % (edge, edge, edge, edge)


def jobs(out):
    """[(svg, path, w, h)] for make_assets.render(); out: its assets folder."""
    p = lambda *parts: os.path.join(out, *parts)
    js = []
    for name, svg in snowman_layers().items():
        for pct in SCALES:
            k = SM_PX_PER_100 / 100 * pct / 100
            js.append((svg, p('holiday', 'snowman-%s-%d.png' % (name, pct)),
                       round(SM_VIEW_W * k), round(SM_VIEW_H * k)))
    pile = pile_svg()
    for pct in SCALES:
        js.append((pile, p('holiday', 'pile-%d.png' % pct), round(PILE_LEN * pct / 100),
                   round((PILE_H + PILE_GLOW) * pct / 100)))
    ball = bauble_svg()
    for px in BAUBLE_SIZES:
        side = round(BAUBLE_VIEW * px / 100)
        js.append((ball, p('holiday', 'bauble-%d.png' % px), side, side))
    for theme in ('dark', 'light'):
        for n in SANTA_SIZES:
            js.append((santa_svg(theme == 'light'), p(theme, 'ui', 'santa-%d.png' % n), n, n))
    return js


if __name__ == '__main__':
    # only the holiday pictures, into ./assets (make_assets.py renders them with everything)
    import make_assets
    make_assets.render(jobs(make_assets.OUT))
    print('ok')
