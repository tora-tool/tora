# Manifest of the classic icons

Which original bitmap each SVG here replaces. The originals are 16 pixel XPM
files that were in `src/icons/` until commit 932b7499; get one with

    git show 932b7499^:src/icons/<name>.xpm

They are the same files as in upstream TOra (tora-tool/tora, `src/icons/`).
The icons of the code outline, the search bar and the XML button were PNG
files instead, in `src/icons/` until commit 1f84e00a (`git show
1f84e00a^:src/icons/<name>.png`); the object icons among them were drawn in
Inkscape, and those drawings, in `src/icons/svg/` until the same commit, are
used here as they are, cropped to the picture.
An SVG has the name the original had, which is also the name TOra loads it by.

At 16 pixels TOra draws the original bitmap itself, kept unchanged in `16/`;
"the SVG" in that column means there is no 16 pixel original to draw; "new"
marks a 16 pixel bitmap made for an icon that had no original of its own.

| SVG | Replaces | At 16 pixels | Batch | Notes |
|---|---|---|---|---|
| `add.svg` | `add.xpm` | `16/add.xpm` | 3 |  |
| `addfile.svg` | `addfile.xpm` | `16/addfile.xpm` | 4 |  |
| `addindex.svg` | `addindex.xpm` | `16/addindex.xpm` | 4 | The same picture as add.xpm, so the same drawing as add.svg. |
| `addproject.svg` | `addproject.xpm` | `16/addproject.xpm` | 4 | The page of toworksheet.xpm, two pixels left, with the plus. |
| `addrecord.svg` | `addrecord.xpm` | `16/addrecord.xpm` | 4 | The record icons share one page of dotted lines, taken from the parts of the originals no badge covers. |
| `addrole.svg` | `addrole.xpm` | `16/addrole.xpm` | 4 |  |
| `addrollback.svg` | `addrollback.xpm` | `16/addrollback.xpm` | 4 | torollback.xpm with the plus. |
| `addtable.svg` | `addtable.xpm` | `16/addtable.xpm` | 4 | The add-icons put the plus of add.xpm, pixel for pixel, on another picture: here table.xpm moved one pixel left and down. |
| `addtablespace.svg` | `addtablespace.xpm` | `16/addtablespace.xpm` | 4 | The tablespace icons put a badge on the drums of tostorage.xpm. |
| `addtemplate.svg` | `addtemplate.xpm` | `16/addtemplate.xpm` | 4 | totemplate.xpm with the plus. |
| `adduser.svg` | `adduser.xpm` | `16/adduser.xpm` | 4 |  |
| `addwatch.svg` | `addwatch.xpm` | `16/addwatch.xpm` | 5 |  |
| `alias.svg` | none: there was no such icon | `16/alias.xpm`, new | 7 | For the alias of a table in the code completion popup. No original: a name tag, drawn in the gray and white of the classic icons so that it stays quiet in a list. |
| `argument.svg` | `argument.png` | `16/argument.png`, unchanged | 6 | Original is 9x7, centered as a button showed it. |
| `awrtool.svg` | `awrtool.xpm` | `16/awrtool.xpm` | 2 | The page of toworksheet.xpm with a letter A. |
| `axis.svg` | `axis.xpm` | `16/axis.xpm` | 3 |  |
| `background.svg` | `background.xpm` | `16/background.xpm` | 3 |  |
| `breakpoint.svg` | `breakpoint.xpm` | `16/breakpoint.xpm` | 5 | Original is 8x8; the SVG keeps it centered in 16, as a button showed it. |
| `canceledit.svg` | `canceledit.xpm` | `16/canceledit.xpm` | 4 |  |
| `changeconnect.svg` | `changeconnect.xpm` | `16/changeconnect.xpm` | 1 | Original is 16x14, drawn one pixel down. |
| `changewatch.svg` | `changewatch.xpm` | `16/changewatch.xpm` | 5 |  |
| `chart.svg` | `chart.xpm` | `16/chart.xpm` | 3 |  |
| `checkcode.svg` | `checkcode.xpm` | `16/checkcode.xpm` | 5 |  |
| `clock.svg` | `clock.xpm` | `16/clock.xpm` | 1 |  |
| `close.svg` | `close.xpm` | `16/close.xpm` | 3 |  |
| `coalesce.svg` | `coalesce.xpm` | `16/coalesce.xpm` | 3 |  |
| `column.svg` | none: there was no such icon | `16/column.xpm`, new | 7 | For a column in the code completion popup. No original of its own: one column of the table of table.xpm, in gray instead of black, since a list shows dozens of them. |
| `commit.svg` | `commit.xpm` | `16/commit.xpm` | 1 | Same bucket as rollback and tooutput. |
| `compile.svg` | `compile.xpm` | `16/compile.xpm` | 2 | The same picture as recall.xpm, so the same drawing as recall.svg. |
| `compilewarning.svg` | `compilewarning.xpm` | `16/compilewarning.xpm` | 5 | The bolt of compile.xpm with a dark red square. |
| `connect.svg` | `connect.xpm` | `16/connect.xpm` | 1 | Original is 16x14, drawn one pixel down. Same plug as changeconnect. |
| `connections.svg` | none: the dock used `connect.xpm` | `16/connections.xpm`, new | 6 | No original of its own. Made from classic pixels: changeconnect.xpm without the drop-down triangle. |
| `copy.svg` | `copy.xpm` | `16/copy.xpm` | 1 |  |
| `copyuser.svg` | `copyuser.xpm` | `16/copyuser.xpm` | 4 | Two of the person of adduser.xpm with a green equals sign. |
| `cut.svg` | `cut.xpm` | `16/cut.xpm` | 1 |  |
| `database.svg` | `database.xpm` | `16/database.xpm` | 4 | The bucket of commit.xpm. |
| `deindent.svg` | `deindent.xpm` | `16/deindent.xpm` | 3 |  |
| `delwatch.svg` | `delwatch.xpm` | `16/delwatch.xpm` | 5 |  |
| `describe.svg` | `describe.xpm` | `16/describe.xpm` | 1 |  |
| `directory.svg` | none: the dock used a style icon | `16/directory.xpm`, new | 6 | No original of its own. Made from classic pixels: fileopen.xpm without the arrow. |
| `disbreakpoint.svg` | `disbreakpoint.xpm` | `16/disbreakpoint.xpm` | 5 | Original is 8x8; the SVG keeps it centered in 16, as a button showed it. |
| `disconnect.svg` | `disconnect.xpm` | `16/disconnect.xpm` | 1 |  |
| `down.svg` | `down.xpm` | `16/down.xpm` | 1 |  |
| `droptablespace.svg` | `droptablespace.xpm` | `16/droptablespace.xpm` | 4 |  |
| `duplicaterecord.svg` | `duplicaterecord.xpm` | `16/duplicaterecord.xpm` | 4 |  |
| `enablebreak.svg` | `enablebreak.xpm` | `16/enablebreak.xpm` | 5 | The sign of stop.xpm with a green double arrow. |
| `eraselog.svg` | `eraselog.xpm` | `16/eraselog.xpm` | 1 |  |
| `erschema.svg` | none: ER Schema shared `awrtool.xpm` with AWR | `16/erschema.xpm`, new | 2 | No original of its own: the ER Schema tool showed awrtool.xpm, the same icon as AWR. The page of awrtool.xpm with two linked entities in place of the A. Its 16 pixel bitmap is new, made from the pixels of awrtool.xpm. |
| `execute.svg` | `execute.xpm` | `16/execute.xpm` | 1 |  |
| `executeall.svg` | `executeall.xpm` | `16/executeall.xpm` | 1 |  |
| `executestep.svg` | `executestep.xpm` | `16/executestep.xpm` | 1 |  |
| `explainplan.svg` | `explainplan.xpm` | `16/explainplan.xpm` | 1 |  |
| `fileopen.svg` | `fileopen.xpm` | `16/fileopen.xpm` | 1 | Original is 16x13, drawn one pixel down. The yellow and white checker of the folder is filled with the color it averages to. |
| `filesave.svg` | `filesave.xpm` | `16/filesave.xpm` | 1 | Original is 14x14, drawn one pixel in from the edges. |
| `filesaveas.svg` | none | the SVG | 1 | No original: the action had no icon. Floppy of filesave.xpm with a pencil. |
| `importdata.svg` | none | the SVG | 1 | No original: a tool new in TOra 4. Table of table.xpm with an arrow coming into it. |
| `filter.svg` | `filter.xpm` | `16/filter.xpm` | 3 |  |
| `findnext.svg` | `find_next.png` | `16/findnext.png`, unchanged | 6 |  |
| `findprevious.svg` | `find_prev.png` | `16/findprevious.png`, unchanged | 6 | The chevron of find_next.png, upside down. |
| `forward.svg` | `forward.xpm` | `16/forward.xpm` | 3 |  |
| `function.svg` | `function.png` | `16/function.png`, unchanged | 6 | The original Inkscape drawing (src/icons/svg/function.svg, removed in commit 1f84e00a), cropped. The older function.xpm, a black f(x), was used only in code that is commented out and is not redrawn. |
| `functioninvalid.svg` | `function-invalid.png` | `16/functioninvalid.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `grid.svg` | `grid.xpm` | `16/grid.xpm` | 3 | The same picture as chart.xpm, so the same drawing as chart.svg. |
| `indent.svg` | `indent.xpm` | `16/indent.xpm` | 3 | Differs from deindent only in the direction of the small green arrow. |
| `index.svg` | `index.xpm` | `16/index.xpm` | 4 | An opaque white square under the table, as in the original. |
| `insertsaved.svg` | `insertsaved.xpm` | `16/insertsaved.xpm` | 1 |  |
| `kill.svg` | `kill.xpm` | `16/kill.xpm` | 3 | The same picture as disconnect.xpm, so the same drawing as disconnect.svg. |
| `legend.svg` | `legend.xpm` | `16/legend.xpm` | 3 |  |
| `lockconnection.svg` | `lockconnection.xpm` | the SVG | 1 | Original is 32x32; the SVG keeps its 32 unit grid. |
| `logging.svg` | `logging.xpm` | `16/logging.xpm` | 3 | The page of eraselog.xpm and the pencil of tosqledit.xpm. |
| `minus.svg` | `minus.xpm` | `16/minus.xpm` | 3 |  |
| `modconstraint.svg` | `modconstraint.xpm` | `16/modconstraint.xpm` | 4 |  |
| `modfile.svg` | `modfile.xpm` | `16/modfile.xpm` | 4 |  |
| `modindex.svg` | `modindex.xpm` | `16/modindex.xpm` | 4 |  |
| `modtable.svg` | `modtable.xpm` | `16/modtable.xpm` | 4 | The mod-icons put the same gray wrench on another picture. |
| `modtablespace.svg` | `modtablespace.xpm` | `16/modtablespace.xpm` | 4 |  |
| `movefile.svg` | `movefile.xpm` | `16/movefile.xpm` | 4 |  |
| `new.svg` | `new.xpm` | `16/new.xpm` | 3 | Original is 16x14, drawn one pixel down. The spark of connect.xpm. |
| `next.svg` | `next.xpm` | `16/next.xpm` | 3 |  |
| `nextbug.svg` | `nextbug.xpm` | `16/nextbug.xpm` | 5 | The bug of todebug.xpm with the plus of add.xpm. |
| `noclock.svg` | `noclock.xpm` | `16/noclock.xpm` | 3 | The stopwatch of clock.xpm under a red sign. The sign is a red and pink checker in the original, drawn as red a little transparent. |
| `nofilter.svg` | `nofilter.xpm` | `16/nofilter.xpm` | 3 |  |
| `offline.svg` | `offline.xpm` | `16/offline.xpm` | 3 |  |
| `online.svg` | `online.xpm` | `16/online.xpm` | 3 |  |
| `outline.svg` | none: the dock used `connect.xpm` | `16/outline.xpm`, new | 6 | No original of its own. Made from classic pixels: the page of indent.xpm without the arrow. |
| `package.svg` | `package.png` | `16/package.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `packageinvalid.svg` | `package-invalid.png` | `16/packageinvalid.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `paste.svg` | `paste.xpm` | `16/paste.xpm` | 1 | The two-olive checker of the clipboard is filled with the color it averages to. |
| `prevbug.svg` | `prevbug.xpm` | `16/prevbug.xpm` | 5 | The bug of todebug.xpm with a minus. |
| `previous.svg` | `previous.xpm` | `16/previous.xpm` | 3 |  |
| `print.svg` | `print.xpm` | `16/print.xpm` | 3 | The olive and silver checker of the printer is filled with the color it averages to, as is its dotted side. |
| `procedure.svg` | `procedure.png` | `16/procedure.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `procedureinvalid.svg` | `procedure-invalid.png` | `16/procedureinvalid.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `querymodel.svg` | none: the dock used `connect.xpm` | `16/querymodel.xpm`, new | 6 | No original of its own. Made from classic pixels: two linked tables in the style of table.xpm. |
| `readtablespace.svg` | `readtablespace.xpm` | `16/readtablespace.xpm` | 4 |  |
| `recall.svg` | `recall.xpm` | `16/recall.xpm` | 1 |  |
| `redo.svg` | `redo.xpm` | `16/redo.xpm` | 1 |  |
| `refresh.svg` | `refresh.xpm` | `16/refresh.xpm` | 1 | Original is 16x14, drawn one pixel down. |
| `replaceall.svg` | `replace_all.png` | `16/replaceall.png`, unchanged | 6 | The chevron of replace_next.png with the lines of replace_all.png. |
| `replacenext.svg` | `replace_next.png` | `16/replacenext.png`, unchanged | 6 |  |
| `return.svg` | `return.xpm` | `16/return.xpm` | 3 |  |
| `returnfrom.svg` | `returnfrom.xpm` | `16/returnfrom.xpm` | 5 | The same picture as insertsaved.xpm, so the same drawing as insertsaved.svg. |
| `rewind.svg` | `rewind.xpm` | `16/rewind.xpm` | 3 |  |
| `rollback.svg` | `rollback.xpm` | `16/rollback.xpm` | 1 |  |
| `savelast.svg` | `previous.xpm (shared)` | the SVG | 1 | No original of its own: the action used previous.xpm. Floppy of filesave.xpm with the triangle of previous.xpm. |
| `saverecord.svg` | `saverecord.xpm` | `16/saverecord.xpm` | 4 |  |
| `scansource.svg` | `scansource.xpm` | `16/scansource.xpm` | 5 | The page of toworksheet.xpm with a lens. |
| `scheduler.svg` | `scheduler.xpm` | the SVG | 5 | Original is 32x32; the SVG keeps its 32 unit grid. |
| `schema.svg` | `schema.xpm` | `16/schema.xpm` | 4 | The boxes of explainplan.xpm, without the lens. |
| `search.svg` | `search.xpm` | `16/search.xpm` | 1 |  |
| `sequence.svg` | `sequence.xpm` | `16/sequence.xpm` | 4 | An opaque white square, as in the original. |
| `shrink.svg` | `shrink.xpm` | `16/shrink.xpm` | 3 |  |
| `single.svg` | `single.xpm` | `16/single.xpm` | 3 |  |
| `sql.svg` | `sql.xpm` | `16/sql.xpm` | 3 | The letters SQL, the bowl of the Q a magnifying lens. |
| `sqlid.svg` | `describe.xpm (shared)` | the SVG | 1 | No original of its own: the action used describe.xpm. Card with "ID" and the lens of describe.xpm, so it differs from describe. |
| `stepinto.svg` | `stepinto.xpm` | `16/stepinto.xpm` | 5 |  |
| `pause.svg` | none: drawn for 4.x | the SVG | 3 | Pause in the PL/SQL Debugger: two blue bars. No bitmap original. |
| `stepover.svg` | `stepover.xpm` | `16/stepover.xpm` | 5 |  |
| `stop.svg` | `stop.xpm` | `16/stop.xpm` | 1 |  |
| `storageextents.svg` | `storageextents.xpm` | `16/storageextents.xpm` | 4 | tobrowser.xpm with a drum in place of the bucket. |
| `synonym.svg` | `synonym.xpm` | `16/synonym.xpm` | 4 | Original is 16x11 with an opaque white background, drawn two pixels down. |
| `table.svg` | `table.xpm` | `16/table.xpm` | 4 |  |
| `toalert.svg` | `toalert.xpm` | `16/toalert.xpm` | 5 | The bucket of commit.xpm with an exclamation mark. |
| `toanalyze.svg` | `toanalyze.xpm` | `16/toanalyze.xpm` | 2 |  |
| `tobackup.svg` | `tobackup.xpm` | `16/tobackup.xpm` | 2 |  |
| `tobrowser.svg` | `tobrowser.xpm` | `16/tobrowser.xpm` | 2 | The small bucket of tooutput, tobrowser, toanalyze, toinvalid, toscript, totuning and tosqledit is the bucket of commit moved 3 pixels left. |
| `tocurrent.svg` | `tocurrent.xpm` | `16/tocurrent.xpm` | 2 |  |
| `todebug.svg` | `todebug.xpm` | `16/todebug.xpm` | 5 |  |
| `togglebreak.svg` | `togglebreak.xpm` | `16/togglebreak.xpm` | 5 | The sign of stop.xpm with the plus of add.xpm and a minus. |
| `toinvalid.svg` | `toinvalid.xpm` | `16/toinvalid.xpm` | 2 | The bolt of recall.xpm on the small bucket. |
| `tolongops.svg` | `tolongops.xpm` | `16/tolongops.xpm` | 5 |  |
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
| `type.svg` | `type.png` | `16/type.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `typeinvalid.svg` | `type-invalid.png` | `16/typeinvalid.png`, unchanged | 6 | The original Inkscape drawing, cropped. |
| `undo.svg` | `undo.xpm` | `16/undo.xpm` | 1 |  |
| `unittest.svg` | `unittest.xpm` | `16/unittest.xpm` | 2 |  |
| `up.svg` | `up.xpm` | `16/up.xpm` | 1 |  |
| `view.svg` | `view.xpm` | `16/view.xpm` | 4 | An opaque white square under the table, as in the original. |
| `wordwrap.svg` | `wordwrap.xpm` | the SVG | 3 | Original is 42x42; the SVG keeps its 42 unit grid. |
| `writetablespace.svg` | `writetablespace.xpm` | `16/writetablespace.xpm` | 4 |  |
| `xmlwrap.svg` | `xmlwrap.png` | the SVG | 6 | Original is 48x48; the SVG keeps its 48 unit grid. |
