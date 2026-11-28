# Manifest of the classic icons

Which original bitmap each SVG here replaces. The originals are 16 pixel XPM
files that were in `src/icons/` until commit 932b7499; get one with

    git show 932b7499^:src/icons/<name>.xpm

They are the same files as in upstream TOra (tora-tool/tora, `src/icons/`).
An SVG has the name the original had, which is also the name TOra loads it by.

At 16 pixels TOra draws the original bitmap itself, kept unchanged in `16/`;
"the SVG" in that column means there is no 16 pixel original to draw; "new"
marks a 16 pixel bitmap made for an icon that had no original of its own.

| SVG | Replaces | At 16 pixels | Batch | Notes |
|---|---|---|---|---|
| `add.svg` | `add.xpm` | `16/add.xpm` | 3 |  |
| `awrtool.svg` | `awrtool.xpm` | `16/awrtool.xpm` | 2 | The page of toworksheet.xpm with a letter A. |
| `axis.svg` | `axis.xpm` | `16/axis.xpm` | 3 |  |
| `background.svg` | `background.xpm` | `16/background.xpm` | 3 |  |
| `changeconnect.svg` | `changeconnect.xpm` | `16/changeconnect.xpm` | 1 | Original is 16x14, drawn one pixel down. |
| `chart.svg` | `chart.xpm` | `16/chart.xpm` | 3 |  |
| `clock.svg` | `clock.xpm` | `16/clock.xpm` | 1 |  |
| `close.svg` | `close.xpm` | `16/close.xpm` | 3 |  |
| `coalesce.svg` | `coalesce.xpm` | `16/coalesce.xpm` | 3 |  |
| `commit.svg` | `commit.xpm` | `16/commit.xpm` | 1 | Same bucket as rollback and tooutput. |
| `compile.svg` | `compile.xpm` | `16/compile.xpm` | 2 | The same picture as recall.xpm, so the same drawing as recall.svg. |
| `connect.svg` | `connect.xpm` | `16/connect.xpm` | 1 | Original is 16x14, drawn one pixel down. Same plug as changeconnect. |
| `copy.svg` | `copy.xpm` | `16/copy.xpm` | 1 |  |
| `cut.svg` | `cut.xpm` | `16/cut.xpm` | 1 |  |
| `deindent.svg` | `deindent.xpm` | `16/deindent.xpm` | 3 |  |
| `describe.svg` | `describe.xpm` | `16/describe.xpm` | 1 |  |
| `disconnect.svg` | `disconnect.xpm` | `16/disconnect.xpm` | 1 |  |
| `down.svg` | `down.xpm` | `16/down.xpm` | 1 |  |
| `eraselog.svg` | `eraselog.xpm` | `16/eraselog.xpm` | 1 |  |
| `erschema.svg` | none: ER Schema shared `awrtool.xpm` with AWR | `16/erschema.xpm`, new | 2 | No original of its own: the ER Schema tool showed awrtool.xpm, the same icon as AWR. The page of awrtool.xpm with two linked entities in place of the A. Its 16 pixel bitmap is new, made from the pixels of awrtool.xpm. |
| `execute.svg` | `execute.xpm` | `16/execute.xpm` | 1 |  |
| `executeall.svg` | `executeall.xpm` | `16/executeall.xpm` | 1 |  |
| `executestep.svg` | `executestep.xpm` | `16/executestep.xpm` | 1 |  |
| `explainplan.svg` | `explainplan.xpm` | `16/explainplan.xpm` | 1 |  |
| `fileopen.svg` | `fileopen.xpm` | `16/fileopen.xpm` | 1 | Original is 16x13, drawn one pixel down. The yellow and white checker of the folder is filled with the color it averages to. |
| `filesave.svg` | `filesave.xpm` | `16/filesave.xpm` | 1 | Original is 14x14, drawn one pixel in from the edges. |
| `filter.svg` | `filter.xpm` | `16/filter.xpm` | 3 |  |
| `forward.svg` | `forward.xpm` | `16/forward.xpm` | 3 |  |
| `grid.svg` | `grid.xpm` | `16/grid.xpm` | 3 | The same picture as chart.xpm, so the same drawing as chart.svg. |
| `indent.svg` | `indent.xpm` | `16/indent.xpm` | 3 | Differs from deindent only in the direction of the small green arrow. |
| `insertsaved.svg` | `insertsaved.xpm` | `16/insertsaved.xpm` | 1 |  |
| `kill.svg` | `kill.xpm` | `16/kill.xpm` | 3 | The same picture as disconnect.xpm, so the same drawing as disconnect.svg. |
| `legend.svg` | `legend.xpm` | `16/legend.xpm` | 3 |  |
| `lockconnection.svg` | `lockconnection.xpm` | the SVG | 1 | Original is 32x32; the SVG keeps its 32 unit grid. |
| `logging.svg` | `logging.xpm` | `16/logging.xpm` | 3 | The page of eraselog.xpm and the pencil of tosqledit.xpm. |
| `minus.svg` | `minus.xpm` | `16/minus.xpm` | 3 |  |
| `new.svg` | `new.xpm` | `16/new.xpm` | 3 | Original is 16x14, drawn one pixel down. The spark of connect.xpm. |
| `next.svg` | `next.xpm` | `16/next.xpm` | 3 |  |
| `noclock.svg` | `noclock.xpm` | `16/noclock.xpm` | 3 | The stopwatch of clock.xpm under a red sign. The sign is a red and pink checker in the original, drawn as red a little transparent. |
| `nofilter.svg` | `nofilter.xpm` | `16/nofilter.xpm` | 3 |  |
| `offline.svg` | `offline.xpm` | `16/offline.xpm` | 3 |  |
| `online.svg` | `online.xpm` | `16/online.xpm` | 3 |  |
| `paste.svg` | `paste.xpm` | `16/paste.xpm` | 1 | The two-olive checker of the clipboard is filled with the color it averages to. |
| `previous.svg` | `previous.xpm` | `16/previous.xpm` | 3 |  |
| `print.svg` | `print.xpm` | `16/print.xpm` | 3 | The olive and silver checker of the printer is filled with the color it averages to, as is its dotted side. |
| `recall.svg` | `recall.xpm` | `16/recall.xpm` | 1 |  |
| `redo.svg` | `redo.xpm` | `16/redo.xpm` | 1 |  |
| `refresh.svg` | `refresh.xpm` | `16/refresh.xpm` | 1 | Original is 16x14, drawn one pixel down. |
| `return.svg` | `return.xpm` | `16/return.xpm` | 3 |  |
| `rewind.svg` | `rewind.xpm` | `16/rewind.xpm` | 3 |  |
| `rollback.svg` | `rollback.xpm` | `16/rollback.xpm` | 1 |  |
| `savelast.svg` | `previous.xpm (shared)` | the SVG | 1 | No original of its own: the action used previous.xpm. Floppy of filesave.xpm with the triangle of previous.xpm. |
| `search.svg` | `search.xpm` | `16/search.xpm` | 1 |  |
| `shrink.svg` | `shrink.xpm` | `16/shrink.xpm` | 3 |  |
| `single.svg` | `single.xpm` | `16/single.xpm` | 3 |  |
| `sql.svg` | `sql.xpm` | `16/sql.xpm` | 3 | The letters SQL, the bowl of the Q a magnifying lens. |
| `sqlid.svg` | `describe.xpm (shared)` | the SVG | 1 | No original of its own: the action used describe.xpm. Card with "ID" and the lens of describe.xpm, so it differs from describe. |
| `stop.svg` | `stop.xpm` | `16/stop.xpm` | 1 |  |
| `toanalyze.svg` | `toanalyze.xpm` | `16/toanalyze.xpm` | 2 |  |
| `tobackup.svg` | `tobackup.xpm` | `16/tobackup.xpm` | 2 |  |
| `tobrowser.svg` | `tobrowser.xpm` | `16/tobrowser.xpm` | 2 | The small bucket of tooutput, tobrowser, toanalyze, toinvalid, toscript, totuning and tosqledit is the bucket of commit moved 3 pixels left. |
| `tocurrent.svg` | `tocurrent.xpm` | `16/tocurrent.xpm` | 2 |  |
| `toinvalid.svg` | `toinvalid.xpm` | `16/toinvalid.xpm` | 2 | The bolt of recall.xpm on the small bucket. |
| `tooutput.svg` | `tooutput.xpm` | `16/tooutput.xpm` | 1 |  |
| `torollback.svg` | `torollback.xpm` | `16/torollback.xpm` | 2 |  |
| `toscript.svg` | `toscript.xpm` | `16/toscript.xpm` | 2 |  |
| `tosecurity.svg` | `tosecurity.xpm` | `16/tosecurity.xpm` | 2 |  |
| `tosession.svg` | `tosession.xpm` | `16/tosession.xpm` | 2 |  |
| `tosgatrace.svg` | `tosgatrace.xpm` | `16/tosgatrace.xpm` | 2 | One blob drawn three times, as in the original. |
| `tosqledit.svg` | `tosqledit.xpm` | `16/tosqledit.xpm` | 2 |  |
| `tostorage.svg` | `tostorage.xpm` | `16/tostorage.xpm` | 2 |  |
| `totemplate.svg` | `totemplate.xpm` | `16/totemplate.xpm` | 2 |  |
| `totemporary.svg` | `totemporary.xpm` | `16/totemporary.xpm` | 2 |  |
| `totuning.svg` | `totuning.xpm` | `16/totuning.xpm` | 2 |  |
| `toworksheet.svg` | `toworksheet.xpm` | `16/toworksheet.xpm` | 2 |  |
| `trash.svg` | `trash.xpm` | `16/trash.xpm` | 3 |  |
| `tree.svg` | `tree.xpm` | `16/tree.xpm` | 3 |  |
| `undo.svg` | `undo.xpm` | `16/undo.xpm` | 1 |  |
| `unittest.svg` | `unittest.xpm` | `16/unittest.xpm` | 2 |  |
| `up.svg` | `up.xpm` | `16/up.xpm` | 1 |  |
| `wordwrap.svg` | `wordwrap.xpm` | the SVG | 3 | Original is 42x42; the SVG keeps its 42 unit grid. |
