# Object description

In the SQL Editor and the PL/SQL Editor, put the cursor on the name of a
table, view or other object and press **F4** (**Describe under cursor**).
TOra opens a **Describe** window with the same tabs the
[Schema Browser](browser.html) shows for that object: for a table its
Columns, DDL, Indexes, Constraints, Data and the rest.

The window belongs to the connection it was opened on, and its title
names the object and that connection. It stays there when the editor's tab
is given another connection or is closed, and it goes when its connection
closes.

The window remembers its size. In the SQL Editor you can have descriptions
shown in its **Columns** tab instead: turn off **Display column
descriptions in own toplevel window** in the
[SQL Editor's preferences](worksheet.html#preferences).

<!-- index: describe; F4; Describe window -->

If TOra does not know the kind of object, it describes it as a table; an
object it cannot show gives the message "cannot be described".

Hovering over the table name in the Columns tab shows what TOra knows of
the table.

The Describe window's **Data** tab can edit rows as in the
[Schema Browser](datatab.html); closing the window with rows posted but
not committed asks whether to commit or roll them back, and so does
closing its connection.
