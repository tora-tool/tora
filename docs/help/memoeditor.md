# Memo editor

The **Memo Editor** shows a long value in a window of its own, with its
lines wrapped. It opens when you double-click a cell of a result grid, or
choose **Display in editor** in the grid's right-click menu. In a grid you
can edit, such as the Data tab of the Schema Browser, a double-click opens
it for a long value (a CLOB, text of several lines, or more than the cell
shows); a short value is typed in its cell. The
[bind variable window](gettingbindparameters.html) opens it with **Edit**,
to write a long value.

## Its toolbar {#toolbar}
<!-- index: Memo Editor; long values; cell editor -->

When the value can be changed (in the Data tab of the Schema Browser, for
example) the toolbar has:

- **Save changes**: puts the text back into the cell.
- **Open file** and **Save file**: load the value from a file, or write it
  to one.
- **Cut**, **Copy**, **Paste** and **Word Wrap**.
- **First**, **Previous**, **Next** and **Last column**: move to the other
  columns of the same row.
- **NULL**: set the value to NULL.

Where the value can be changed, **Return** starts a new line of the text.
**Esc** or the close button closes the window; if you changed the value,
TOra asks whether to put the change back into the cell. Where the value
cannot be changed, **Return** and **Esc** both close the window.

## JSON values {#json}
<!-- index: JSON; Memo Editor, JSON view -->

When the value is a JSON object or array, whatever the type of its column
and whichever database it comes from, the toolbar's **JSON** button shows it
laid out: one member or element a line, indented by its depth, with colors
for names, text and numbers. The boxes in the margin fold an object or an
array into one line, and **Fold** folds or unfolds them all below the first
level.

Nothing of the value is changed by this: every number keeps its digits, and
the names keep their order. The view is for reading; **JSON** switched off
shows the text as it is stored, and that is what **Save changes** puts back.

A value that cannot be changed opens in the JSON view (TOra remembers when
you switch it off); a value that can be changed opens as its text.
