# TOra's classic icons

The SVG files here are TOra's original 16 pixel toolbar icons redrawn as
vectors. They keep the shapes, colors and meaning of the bitmaps; only the
edges are new, so they stay sharp at any size. `MANIFEST.md` lists which
original each one replaces.

The original bitmaps are kept, unchanged, in `16/` (XPM files, and PNG files
for the few icons whose originals were PNG). At 16 pixels TOra draws the
bitmap, whose pixels were placed by hand, and at every other size the SVG;
on a display with a device pixel ratio of 2, a 16 pixel icon is 32 device
pixels and so drawn from the SVG. An original smaller than 16 by 16 is
centered, as a toolbar button centered it. An original drawn larger than 16
has no 16 pixel bitmap and is drawn from the SVG at every size.

A few icons had no original of their own, because they shared another's
(`sqlid`, `savelast`, `erschema`) or had none (the docked windows). They are
put together from parts of classic icons; where a 16 pixel bitmap was made
for one, from classic pixels, the manifest marks it as new.

The icons are loaded by name through `toIcons::icon()`
(`src/core/toicons.h`), from `:/icons/<name>.svg` and, for 16 pixels,
`:/icons/16/<name>.xpm` or `.png`; `icons.qrc` lists them.

How they are drawn:

- The view box is the original's pixel grid (16 by 16, or the original's
  own size where it was larger), so one unit is one original pixel. An
  original smaller than its grid is drawn where Qt placed it in a 16 pixel
  button.
- One pixel outlines are one unit wide and run through pixel centers, so the
  icons are crisp at 16 pixels.
- Colors are those of the original palette. Where a bitmap used a one pixel
  checker to mix two colors, the area is filled with the mixed color.
- Colors are fixed, as the bitmaps did not follow the color scheme.
- The object icons of the code outline (function, package, procedure, type)
  were drawn in Inkscape; their SVGs are those drawings, cropped to the
  picture, rather than tracings.

`contact-sheet-<batch>.png` shows each original next to the icon as TOra
draws it, at 16, 24, 32 and 48 pixels. The tools that make the sheets and
help trace the originals are in `utils/icons/classic`.
