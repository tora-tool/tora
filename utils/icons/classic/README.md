# Tools for the classic icons

Tools for redrawing TOra's original bitmaps as the SVG icons in
`src/icons/classic`. Run them from the top of the repository. The originals
are read from git: `src/icons/<name>.xpm` as it was before commit 932b7499
removed it, and for the icons whose originals were PNG files,
`src/icons/<name>.png` as it was before commit 1f84e00a (`sheet.py` knows
which).

- `trace.py <name>...` prints an original as a grid of its XPM characters
  with the palette, to trace it. One SVG unit is one original pixel.
- `iconrender`, built from `render.cpp` and `CMakeLists.txt`, draws icons
  through TOra's own `toIcons` code and resource lists, so it shows what
  TOra shows. It needs Qt 6 Gui and the Qt SVG image plugin at run time.
- `sheet.py` draws a contact sheet: each original next to the icon as TOra
  draws it, at 16, 24, 32 and 48 pixels. With `--zoom` it draws each
  original enlarged eight times next to its SVG at 128 pixels instead, to
  check a tracing. It needs Pillow.

Build the helper outside TOra's build and draw a sheet:

    cmake -S utils/icons/classic -B /tmp/iconrender -G Ninja
    ninja -C /tmp/iconrender
    QT_QPA_PLATFORM=offscreen utils/icons/classic/sheet.py /tmp/iconrender/iconrender \
        src/icons/classic/contact-sheet-2.png "Batch 2: Tools toolbar" toworksheet tobrowser

A name given as `new=old` is an icon with no original of its own, shown next
to the original `old` it used to share.

The helper compiles the resource lists in, so build it again after adding
an icon.
