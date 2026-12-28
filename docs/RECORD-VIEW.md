# The single record view

The Data tab shows a table's rows in a grid. The single record view shows one of those rows with a
line per column, for tables too wide to read across. This note is the design of the view and the
comparison with the form it replaces.

## What was wrong with the form

The form (`src/result/toresultdatasingle.cpp`) built a line edit and a NULL box per column and
copied the row's values into them. From then on there were two copies of the row, and the form had
to notice every way in which they could come apart: a row deleted, added or duplicated, the rows
read again, a field typed into and not left, a NULL box ticked and unticked, a value the line edit
cannot hold (bytes, a LOB, a long text). Each one it missed stored a value in another row than the
one it was typed for, or lost what was typed. It also had rules of its own that differed from the
grid's: which values may be edited, what an emptied field means, when the large editor opens, and
whether Read Only applies.

## The design

There is one copy of the row: the grid's model. The view is a table of its own on the same model,
turned on its side for one row.

| Part | What it does |
|---|---|
| `toRecordModel` | A model over the grid's model. Its rows are the table's own columns as the grid's model names them (never a copy of the key), its one column is the value of the row it stands on. It holds no values: every read, every flag and every write goes to the grid's model for that row and column. It keeps the row as a persistent index of the grid's model, so the row is still the same row when others are added or taken out above it. |
| `toRecordDelegate` | The grid's delegate class (`toResultOneLine`), given the grid's model and cell in place of the view's. An emptied field is NULL where the column takes one, a field entered and left writes nothing, and a long text is not cut, because it is the same code. |
| `toResultRecord` | The table view. A cell opens for typing, or the large editor opens, by the grid's own rule (`toResultTableViewEdit::largeEditorFor`). Read Only is the grid's: the view asks the grid whether cells may be changed. Its menu holds the grid's entries for one cell. |
| The gate, `toResultTableData::endEdit()` | Whatever is being typed, in the grid or in the view, is put into the model and its editor closed. It runs before the row shown changes (First, Previous, Next, Last), before the view opens or closes, before Add, Duplicate and Delete, before Post, Commit, Rollback, Refresh, a filter or sort change, and before the tab asks whether it may close. Nothing typed is dropped without the model knowing of it, so the questions the Data tab asks about changes cover it. |

One reading, one model. The grid's model reads, and then it is ready: its columns are known and its
first rows are in (`toResultModelEdit::state()`). Rows read again are another model. While a model
reads it refuses to add, delete or set anything, and it never lets a copy of the key be set; the
Data tab's Add, Duplicate and Delete are off, nothing is posted, and the view has no line. Which
columns are the table's own is the model's to say, from the key columns it was made with, so it
does not depend on when the grid hides them. A new row wished for while a post has the rows read
again belongs to that reading and ends with it.

Rows going and coming:

- A row taken out above or below: the view stays on its row.
- Its own row taken out: the view shows the row the grid's cursor went to, and closes with the last row.
- The rows read again: the view closes its editor and has no line while the model reads. When it is
  ready, the row shown before is looked for by its key, the copies of the key the model holds for
  every row (`rowKey`, `rowOfKey`); more rows are asked for only as far as they had been read when
  the row was shown. Found, it is shown wherever it stands now. Not found, or found twice, or a new
  row (it has no key until the database gives one), the view stands on no row, has no lines and
  says why in their place; nothing can be typed then. It never goes to the row at the same place:
  that is another row. A table the view has not shown a row of opens on its first row.
- The cursor stays on its column, found by the column's name.
- A row being typed into stays. The user's own First, Next, Add and the rest go through the gate,
  which ends the edit first. Anything else that moves the grid's cursor meanwhile does not move the
  view (`toResultRecord::show` refuses another row while a line is typed into), and the cursor is put
  back on the row shown. The row shown again changes nothing, so what is typed stays as typed. The
  Data tab says whether a row is being typed into, in the grid or in the view
  (`toResultTableData::beingEdited()`), and the assistant asks it before it changes a row, triggers
  an action or sets a control: it is refused then and told why.
- Add and Duplicate: the gate, then the new row, and the view shows it. It is the row the cursor is on in the grid as well.
- Delete in the view deletes the row shown, whatever was selected in the grid before the view opened.

The grid and the view are never shown together. When the view opens, the grid's cursor and
selection are the row shown, and they follow it from row to row.

## Compared with the form

| | Form | View |
|---|---|---|
| Copies of the row | two | one |
| Bytes | read-only field, by a rule of its own | not editable, by the model's flags, as in the grid |
| LOB | could be typed over with its description | not typed into; opened as the grid opens it |
| Long text | a line edit | the cell's editor or the large editor, by the grid's rule |
| NULL | a box beside each field, with the value kept for unticking | shown as the grid shows it; a field emptied in place is NULL where the column takes one, and the large editor has its NULL box |
| "Edit" button per field | yes | none: a double click or the menu opens the large editor |
| Read Only | not applied | applied |
| Typed and not left, then Next or close | lost | stored first (the gate) |
| Position | bar with "row / rows" | the same |

## What goes when the view is accepted

- `src/result/toresultdatasingle.cpp` and `.h`, with their entries in `src/sources.cmake` and in
  `src/result/toresulttabledataui.ui`.
- In `src/result/toresulttabledata.cpp`: `updateForm()` and the calls on `Form`.
- In `src/main/tosmoketestdata.cpp`: the `FormEdits` switch. The steps it holds back are pointed at
  the view and run again.

`toParamGetButton` stays: the window that asks for bind variables uses it.
