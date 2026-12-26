# Schema Browser

The Schema Browser lists the objects of a schema (tables, views, code and
more) and shows everything about the one you choose: its columns, DDL,
indexes, grants, data. Open it with **Database > Schema Browser** or the
**Schema Browser** button on the toolbar.

On the left is the list of objects of one kind; on the right, tabs about
the object chosen in the list.

![The Schema Browser showing the columns of a table, here on PostgreSQL](images/schema-browser-columns.png)

## Choosing what to list {#listing}
<!-- index: object kinds; schema, choosing -->

- The **drop-down list** at the top left chooses the kind of object:
  DB Links, Directories, Functions, Indexes, Packages, Procedures,
  Sequences, Synonyms, Tables, Triggers, Types or Views. The browser opens
  on Tables. If you prefer tabs, right-click the list and choose **Show the
  kinds of object as tabs**; right-click the tabs to go back.
- The **Schema** box of the main toolbar chooses whose objects are listed. It
  opens on the connection's schema, or else your own.
- **Update from DB** (**F5**) reads the list again, after changes made
  elsewhere.

On Oracle the lists come from the `DBA_` dictionary views when your login
may read them (through `SELECT_CATALOG_ROLE`, `SELECT ANY DICTIONARY` or a
grant on the views), and then show every object of the schema. Otherwise
they come from the `ALL_` views, which show only the objects your login has
a privilege on. TOra finds out which it is once, in the background,
when the connection is made; the same choice holds for the pages of an object (columns,
indexes, constraints, dependencies, the DDL) and for the code tree.

## Filtering the list {#filter}
<!-- index: filter, object list; quick filter -->

Type in the filter box above the list (its example reads
`Filter names: emp*  *_hist`) to narrow the list as you type:

- A plain word matches names containing it: `emp` finds EMPLOYEES and
  EMP_DETAILS_VIEW.
- With `*` (any characters) or `?` (one character) the pattern must fit the
  whole name: `*_hist` finds names ending in _HIST.
- Several words, separated by spaces or commas, find names matching any of
  them.

Case does not matter. **Esc** empties the box; **Ctrl+Alt+F** moves to it.

**Object list filter** (**Ctrl+Shift+G**) filters by more: names that start
with, end with or contain a text, a list of names, a regular expression;
tablespaces to include or exclude (this needs access to
`DBA_TABLESPACES`); **Ignore Case** and **Invert selection**. **Remove the
object list filter** (**Ctrl+Shift+H**) shows everything again.

## Tables {#tables}
<!-- index: table tabs; columns; DDL; indexes; constraints; grants -->

| Tab | Shows |
|---|---|
| **Columns** | The table's comment, and each column's name, type, default, whether it may be NULL, histogram and comment. |
| **DDL** | The statements that create the table. |
| **Indexes** | One line per column of each index, as in Toad (name, uniqueness, column, order, position, type, status); below it, the details of the index under the cursor. |
| **Constraints** | Primary key, unique, foreign key and check constraints with their columns and conditions. |
| **References** | The foreign keys of other tables that point at this one, and the objects that depend on it. |
| **Grants** | Who may do what with the table. |
| **Triggers** | The table's triggers and their events. |
| **Data** | The rows, to view and edit; see [Editing data](datatab.html). |
| **Information** | The table's settings and statistics from `ALL_TABLES` (or `DBA_TABLES`, see above). |
| **Statistics** | The history of the table's statistics (needs DBA rights). |
| **Partitions** | The partitions of a partitioned table. |
| **Extents** | Where the table is stored (needs DBA rights); see [Extents](#extents). |
| **Diagram** | The table and its related tables, drawn with Graphviz (on Linux, when it is installed). |

With PostgreSQL, **Information** shows the table's owner, kind,
tablespace, estimated rows, sizes, its numbers of indexes and triggers,
and when it was last analyzed and vacuumed. With PostgreSQL the **SQL**
tab of a view shows the whole `CREATE OR REPLACE VIEW` statement; with
MySQL and MariaDB it shows the statement as the server writes it, with
the view's definer and security. MySQL, MariaDB and
PostgreSQL have fewer tabs for each kind of object than Oracle.

## Code {#code}
<!-- index: packages; procedures; compile; Load in PL/SQL Editor -->

For Packages, Procedures, Functions and Types the list is a tree: a package
shows its specification and body. An invalid object has a different icon.

The toolbar above the list has:

- **Compile**: compiles the object. If it has errors, TOra offers to open it
  in the [PL/SQL Editor](plsqleditor.html), where the errors are marked on
  their lines.
- **Load in PL/SQL Editor**: opens it to edit. Double-clicking does the
  same. The object's connection must be the current one.

The tabs show the **Declaration** (specification), the **Body**, the
**Grants**, the **Dependencies** and the **DDL**. A package opens on its
body, or on its declaration when it has no body.

## Extents {#extents}

The **Extents** tab of a table or an index shows what its extents add up
to and where they lie, drawn from the list of extents below it. The
heading gives the number of extents, the space allocated, the number of
data files and the size of a block.

- **One extent** is a mark in the strip of its data file, with its blocks.
- **Several extents in one file** are drawn in the strip as the stretches
  of blocks they take, and a line below says what share of the file that is
  and in how many stretches.
- **Extents in several files** have a bar for each file, colored by the
  size of the extents. **Allocated size** and **Extent count** choose what
  the bars measure. Click a file to see its sizes beside the bars and its
  strip below them.

Where the extents have more than one size, a button for each size draws the
extents of that size strongly and the others faintly; **All sizes** shows
them alike again.

The list and the drawing go together: select a row and its extent is marked
in the strip; click an extent in the strip and its row is selected. **Zoom
to extent** shows the blocks around the marked extent, **Whole file** the
file again. Keep the pointer on a mark for its blocks and size.

The strip tells the object's blocks from the others. What is not the
object's is not called free: other objects may be there. A login that may
not read the list of data files sees the strip from the object's first
block to its last, without the file's size.

## Other objects {#others}

- **Views**: Columns, the view's SQL, Triggers, Data, Grants, Dependencies
  and DDL.
- **Indexes**: Columns, Information, Extents and DDL.
- **Sequences** and **Synonyms**: their details, Grants and DDL.
- **Triggers**: details, code, columns, grants, dependencies and DDL.
- **DB Links**: details, the synonyms that use the link, and DDL. **Test
  DBLink** on the toolbar tries the link.
- **Directories**: the directory objects and their DDL.

## What the Schema Browser does not do {#limits}

The Schema Browser shows objects; it does not create, change or drop them.
Use the SQL Editor for `CREATE`, `ALTER`, `DROP`, `TRUNCATE` and the like.
