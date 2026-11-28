# TOra's classic icons

The SVG files here are TOra's original 16 pixel toolbar icons redrawn as
vectors. They keep the shapes, colors and meaning of the bitmaps; only the
edges are new, so they stay sharp at any size. `MANIFEST.md` lists which
original each one replaces.

The icons are loaded by name through `toIcons::icon()`
(`src/core/toicons.h`), from `:/icons/<name>.svg`. A name is listed in either
`icons.qrc` here or `../lucide/icons.qrc`, never both, so while the set is
being redrawn an icon comes from this directory once it exists here and from
the Lucide set until then.

How they are drawn:

- The view box is the original's pixel grid (16 by 16, or 32 by 32 for
  `lockconnection`), so one unit is one original pixel. An original smaller
  than its grid is drawn where Qt placed it in a 16 pixel button.
- One pixel outlines are one unit wide and run through pixel centers, so the
  icons are crisp at 16 pixels.
- Colors are those of the original palette. Where a bitmap used a one pixel
  checker to mix two colors, the area is filled with the mixed color.
- Colors are fixed; unlike the Lucide set, nothing is drawn in
  `currentColor`, just as the bitmaps did not follow the color scheme.

`contact-sheet-<batch>.png` shows each original next to its SVG at 16, 24, 32
and 48 pixels; the SVGs there are rendered by Qt's SVG image plugin, the one
TOra uses.
