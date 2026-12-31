# Editing data

The **Data** tab of a table in the [Schema Browser](browser.html) shows its
rows and lets you change them: edit, **Post** the changes to
the table, then **Commit** or **Roll back**.

![The Data tab of a table, here on PostgreSQL](images/schema-browser-data.png)

## Editing rows {#editing}
<!-- index: Data tab; edit table data; add row; delete row -->

- Click a cell and type to change it.
- Hold the mouse button and move over cells to mark them, to copy them for
  example. That changes nothing.
- **Add a new record** adds an empty row; **Duplicate an existing record**
  adds a copy of the marked row. Both post what was edited before
  them first, as leaving the edited row does, and the single record view
  shows the new row. A new row sends only the cells that were given a
  value: a column left alone gets its default, its number or its
  expression from the database. A new row that was given no value at all
  stays where it is, marked as new, and is not sent to the database, by
  **Post** or **Commit** either: nothing under it moves. Type into it when
  you want the row. Delete on it takes it out, and so does whatever reads
  the rows again: **Refresh**, a rollback, a filter or another table.
- The copy that Duplicate adds shows what the grid has of the row. When
  the copy is posted the database itself copies the row as it is stored
  then: every column, also one the grid does not show, with what was
  typed into the copy in place of the row's values. Type a key of its
  own into the copy unless the database numbers it. If the row is gone
  by then, or the key does not tell it from every other row, nothing is
  stored and the status line says why. With **Check Changes** on, the
  row is first compared with what the copy shows of it: a row that was
  changed since you duplicated it is not copied, and the status line
  names the columns that differ. **Refresh**, and duplicate it again.
  With Check Changes off the copy has what the row holds when the copy
  is posted. One Duplicate stores one row or none. In a table
  without a key, and for a row that was posted and is not found again
  by its key, the copy is what the grid shows.
- **Delete current record from table** deletes the marked rows. The
  **Delete** key deletes them too, after asking.
- With no row marked, Delete and Duplicate do nothing and the status line
  says so. In the single record view they act on the row shown.

What is typed goes to the database as a text, which the database reads by
the column's type and refuses when it does not fit. On MySQL and MariaDB a
BIT column is the exception, because the server stores the bytes of a text
there: it is sent a number, so `5` typed into it is the number 5, and a
text that is no whole number (`0x05`, `true`, `5.00`) is refused in a
strict session, as sessions are unless set otherwise. A year of one or two
digits in a YEAR column is the one the server reads in it (`98` is 1998,
`00` is 2000), but for `0`: the grid shows the year 0000 so, and it is
taken as that.

Edited rows are shown in italics and blue, added rows in bold and green,
deleted rows struck through. NULL values are shown dimmed.

## Post, Commit, Rollback {#post}
<!-- index: Post; Commit; Rollback; uncommitted rows -->

Editing happens in three steps:

1. **Post** writes your edited rows to the table. Moving the cursor to
   another row posts the row you left; deleting a row posts at once.
   Posted rows are written, but only you see them until you commit.
2. **Commit** makes the posted rows permanent and visible to others.
3. **Rollback** undoes the posted rows instead and reads the table again.

Commit reads nothing again: the grid already shows the rows as they were
written.

The Data tab works in a database session of its own, so committing or
rolling back here does not touch the transactions of your SQL Editors.
While rows are posted but not committed, the status bar shows
**Uncommitted changes**, and closing the table or the Schema Browser asks
whether to **Commit**, **Rollback** or **Cancel** (keep it open).

While your posted rows wait, the tab goes on seeing what others commit:
**Refresh** shows the table as it is now, with your posted rows in it,
and a change is checked against the row as it is stored at that moment.
On MySQL and MariaDB the tab's transaction reads at READ COMMITTED for
this, whatever level the session has; your SQL Editors keep theirs. A
server that writes its binary log in STATEMENT format refuses changes
at that level, so there the level is left alone and the tab keeps the
picture of its first read until you commit or roll back.

After a Post each row that was written is read back by its key, and the
grid shows what the table holds: a value as the database stored it, and
whatever a trigger, a default or a computed column set. Nothing in the
grid moves for that, and the table is not read again. A row that is not
found again by its key, because a trigger gave it another one for
example, keeps what was typed and takes no further change until
**Refresh**; the status line says so. Oracle finds a row by its address
and PostgreSQL returns the key a changed row has, so there such a row
is found.

MySQL and MariaDB can store a value changed and say so in a warning: a
number rounded to the decimals of its column, or, in a session without
strict mode, a text cut to the column's length. The line that says what
was posted then gives the warnings as well.

While **Post** is waiting, you can work in another tool. A row is locked
before it is changed or deleted, and the database is told to wait no
longer than five seconds for a row that another session holds: it then
says so, and nothing is posted. A statement that writes is asked to stop
after five seconds. Reading a posted row back takes as long as its
values take to arrive (the status line says "reading the row back") and
is stopped only after 60 seconds. If a statement or the cancel request
is still running 15 seconds after TOra asked for the stop, TOra sets that
session aside for rollback and closure. You can no longer commit earlier
changes in that session. The database may still hold locks until it
responds. Check the table before you retry.

**Cancel edit** forgets edits not yet posted and reads the rows again.

A view, or a table TOra cannot find a key for, cannot be changed: TOra
keeps your edit, says why it cannot post it, and posts nothing.

A row is changed and deleted by the values of its key as they were read.
On MySQL and MariaDB some keys are not read exactly, and two rows then
cannot be told apart: a `FLOAT`, of which the server gives six digits; a
`TIME`, `DATETIME` or `TIMESTAMP` with more than three digits of a second,
which arrives rounded to the millisecond; and a `TIMESTAMP` where the
session's time zone sets its clocks back, since two moments an hour apart
read alike there. On PostgreSQL a `real` or `double precision` key is
not read exactly while the server rounds what it gives
(`extra_float_digits` below 1). TOra posts nothing for such a table and
names the column: change or delete such a row with a statement in the
SQL Editor. The same holds for a key of a type that is not on TOra's
list of types read exactly, such as `money` on PostgreSQL: a type TOra
does not know is not taken for exact. On Oracle a row is known by its
ROWID.

## Sorting and filtering {#filter}
<!-- index: sort and filter; named filters; WHERE clause -->

**Sort and filter** opens a window to choose which rows are shown, and in
which order.

- On the **Filter** tab, choose a column, a comparison (`=`, `<>`, `LIKE`,
  `IN`, `BETWEEN`, `IS NULL` …) and a value, and add the condition with
  **AND** or **OR**; brackets group conditions. The condition is written
  into a WHERE box, where you can also write or change it by hand.
- On the **Sort** tab, move columns into the sort order, ascending or
  descending.
- **Use for all tables** applies the filter to every table, not only this
  one.

To keep a filter, type a name in **Filter name** before **OK**. The
button's drop-down lists the filters kept for the table, to apply one, and
**Remove the filter**. **Delete** in the window removes a kept filter.

## Other buttons {#buttons}

| Button | Does |
|---|---|
| **Single record view** | Shows the current row with a line per column, for tables too wide to read across. It is the grid's row turned on its side: a line is edited as its cell is, an emptied text is NULL where the column takes one, a double click opens a long value in the large editor, and **Read Only** holds. The row buttons go from row to row; Add, Duplicate and Delete work on the row shown. What is being typed is stored before the view goes to another row or closes. When the rows are read again, after Refresh, Commit or a post, the view stays on its row wherever that row stands now. If the row is not among the rows read, or was a new row, which gets its key from the database, the view shows no row and says so; First, Next and Last show one. In a table or view without a key the view stays at the row's place and says that it is the place: another row may stand there. Where the key is of a kind TOra does not read exactly (a FLOAT, a time with more digits of a second than the driver gives), a neighbor's key may read the same: no row is taken for it, and the view shows none. |
| **Export the rows to a file** | Opens the [export window](lists.html#export). |
| **Stop reading rows** | Stops fetching a large table. |
| First, previous, next and last row | Move through the rows. |
| **Refresh data** | Reads the rows again. |
| **Σ** | Count, sum, average, smallest and largest value of the selected cells. |
| **Read Only** | Shows the rows without letting you change them. What you typed before you tick it is posted first; if the database refuses that, the box stays unticked. |
| **Auto Refresh** | On: reads the rows as soon as you choose a table. Off: only when you press Refresh, useful for large tables. |
| **Check Changes** | Before a row is changed or deleted it is read by its key and locked. On, as it is from the start: the row is compared with what the grid shows, and a row that someone else changed since it was read is not changed or deleted; the window names the columns that differ. A row nobody touched is saved, also when a row beside it was changed. Long values (LOBs), bytes and values TOra does not read whole (objects, collections, ANYDATA, geometries) are not compared. On Oracle the database's own mark of a row's last change stands in for them when the row is deleted or one of those values is written: a row that was changed since the tab read its rows, or that is stored next to one that was, is not written, and neither is a row the tab itself changed and committed since; Refresh reads the rows again, and then it is. The row a copy is made from is compared the same way, without a lock, with what the copy shows of it. Off: the row is found by its key alone and written. On or off, a row that is gone, or a key that more than one row has, is refused. |
| **Sort by PK**, **Desc** | Sort the rows, unless the filter sorts them. On Oracle they are sorted by ROWID, roughly the order they were stored in. |
