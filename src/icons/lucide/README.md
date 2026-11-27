# TOra's icons

The SVG files here are TOra's action, object and tool icons. Each is named
after what it stands for in TOra and loaded by that name through
`toIcons::icon()` (`src/core/toicons.h`).

They are made from the [Lucide](https://lucide.dev) icon set, version 1.82.0,
which is under the ISC license (`LICENSE.lucide`). An icon is either a Lucide
icon unchanged or a Lucide icon made smaller with a second one as a badge in
its corner. The first line of each file names its sources.

Do not edit the files by hand. The table of names is in
`utils/icons/make_icons.py`; to add or change an icon, edit the table and run

    python3 utils/icons/make_icons.py <lucide-static>/icons src/icons/lucide

with the `lucide-static` package of the version above unpacked, then add the
new file to `icons.qrc`.

Lines drawn in `currentColor` take the text color of the palette when TOra
draws the icon, so the set suits light and dark color schemes. A few icons
have a fixed color that carries a meaning: green for running or adding, red
for stopping or removing, amber for compiling.
