# Saffron artwork

Every brand picture of Saffron media player, in a dark and a light version, is
drawn as vector art and rendered to the sizes the program needs.

- `svg/` holds the hand-drawn pictures (holiday, easter egg, no-cover art,
  installer side picture). They open in any SVG editor.
- `holiday_assets.py` renders the Christmas theme's pictures (the snowman in
  three layers, the snow pile, the bauble knob and the Santa title-bar icon)
  from `svg/snowman.svg`, `svg/pile-defs.svg` and its own shapes; `make_assets.py`
  runs it.
- `make_assets.py` generates the app icon, the in-app mark and the Preferences
  section icons from one set of shapes, renders everything with `render.js`,
  and writes the results to `assets/` next to it, including `saffron.ico`.
- The program uses copies of these files: `modules/gui/qt/pixmaps/saffron/`,
  `share/icons/saffron/` and `extras/package/win32/`. Copy new renders there
  after a change.

Requirements: Python 3 with Pillow, Node.js and the `playwright-core` package
with a Chromium browser (`npm install playwright-core` and
`npx playwright install chromium`).

    python make_assets.py

`replace_upstream_art.py <source root>` redraws the icon sets kept for other
platforms (`share/icons`, the 512 px icon and the macOS resources) from the
same sources, keeping their file names.
