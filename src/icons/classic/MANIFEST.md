# Manifest of the classic icons

Which original bitmap each SVG here replaces. The originals are 16 pixel XPM
files that were in `src/icons/` until commit 932b7499; get one with

    git show 932b7499^:src/icons/<name>.xpm

They are the same files as in upstream TOra (tora-tool/tora, `src/icons/`).
An SVG has the name the original had, which is also the name TOra loads it by.

| SVG | Replaces | Batch | Notes |
|---|---|---|---|
| `changeconnect.svg` | `changeconnect.xpm` | 1 | Original is 16x14, drawn one pixel down. |
| `clock.svg` | `clock.xpm` | 1 |  |
| `commit.svg` | `commit.xpm` | 1 | Same bucket as rollback and tooutput. |
| `connect.svg` | `connect.xpm` | 1 | Original is 16x14, drawn one pixel down. Same plug as changeconnect. |
| `copy.svg` | `copy.xpm` | 1 |  |
| `cut.svg` | `cut.xpm` | 1 |  |
| `describe.svg` | `describe.xpm` | 1 |  |
| `disconnect.svg` | `disconnect.xpm` | 1 |  |
| `down.svg` | `down.xpm` | 1 |  |
| `eraselog.svg` | `eraselog.xpm` | 1 |  |
| `execute.svg` | `execute.xpm` | 1 |  |
| `executeall.svg` | `executeall.xpm` | 1 |  |
| `executestep.svg` | `executestep.xpm` | 1 |  |
| `explainplan.svg` | `explainplan.xpm` | 1 |  |
| `fileopen.svg` | `fileopen.xpm` | 1 | Original is 16x13, drawn one pixel down. The yellow and white checker of the folder is filled with the color it averages to. |
| `filesave.svg` | `filesave.xpm` | 1 | Original is 14x14, drawn one pixel in from the edges. |
| `insertsaved.svg` | `insertsaved.xpm` | 1 |  |
| `lockconnection.svg` | `lockconnection.xpm` | 1 | Original is 32x32; the SVG keeps its 32 unit grid. |
| `paste.svg` | `paste.xpm` | 1 | The two-olive checker of the clipboard is filled with the color it averages to. |
| `recall.svg` | `recall.xpm` | 1 |  |
| `redo.svg` | `redo.xpm` | 1 |  |
| `refresh.svg` | `refresh.xpm` | 1 | Original is 16x14, drawn one pixel down. |
| `rollback.svg` | `rollback.xpm` | 1 |  |
| `savelast.svg` | `previous.xpm (shared)` | 1 | No original of its own: the action used previous.xpm. Floppy of filesave.xpm with the triangle of previous.xpm. |
| `search.svg` | `search.xpm` | 1 |  |
| `sqlid.svg` | `describe.xpm (shared)` | 1 | No original of its own: the action used describe.xpm. Card with "ID" and the lens of describe.xpm, so it differs from describe. |
| `stop.svg` | `stop.xpm` | 1 |  |
| `tooutput.svg` | `tooutput.xpm` | 1 |  |
| `undo.svg` | `undo.xpm` | 1 |  |
| `up.svg` | `up.xpm` | 1 |  |
