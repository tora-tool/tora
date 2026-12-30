# Storage Manager

**Database > Administer > Storage Manager** shows the tablespaces and data
files of the database, how full they are, and what is stored where. It
works with Oracle only and needs DBA rights.

## What it shows {#view}
<!-- index: tablespaces; data files; free space; extents -->

The tree lists the tablespaces, with their data files under them, and how
much space each has and uses. The **Used/Free** bar is of the size
allocated now; **Autoextend** tells how far the files may still grow.
**Show what takes the space** adds, below, a view of the chosen tablespace:

- its segments summed as tables, indexes, LOBs and other, beside its data
  files with how full each is. Both sides describe the same used space; the
  curves between them do not say which kind lies in which file.
- the **largest segments**, fifty at most, with a filter by name and by
  kind. The line under the list says how many segments the tablespace has.
- for the file chosen (press its row in the view or in the tree): a strip of
  the file with its free ranges, how much is free, in how many ranges, the
  largest of them, and the **free space at the end of the file**. That last
  figure is as far as the file could be made smaller at most. The database
  lists the space of dropped objects still in the recycle bin as free, so
  until they are purged the file may shrink by less than the figure says. **Which segment is last?** names the segment that stands in the
  way. It reads the list of extents, which can take minutes on a large
  database, so it runs only when asked and can be stopped.

A section the login may not read says so in place of its figures, and a
figure that was not read is shown as not known, never as zero. A temporary
tablespace shows its files only: it holds no lasting segments. An offline
file has no free space listed by the database.

**Show
tablespaces or just datafiles** switches between the two lists. **Refresh**
(F5) reads it all again.

## Changing storage {#changes}
<!-- index: tablespace online; read only; add datafile -->

These buttons run `ALTER TABLESPACE` **at once, without asking**:

- **Take tablespace online**; **Set tablespace default to logging** or
  **no logging**; **Allow read write access** or **Set tablespace to read
  only**; **Coalesce tablespace**.

**Take tablespace offline** asks how (**Normal** or **Temporary**).
**Move datafile** asks for the new file name and renames the file.

The buttons are enabled according to the tablespace's state.

**Create new tablespace**, **Modify tablespace**, **Add datafile to
tablespace** and **Modify file** open a window with the details to fill in,
with a button to see the SQL before you press **Ok**. A new data file is
made only where there is no file of that name: the database refuses the
statement otherwise, and the file that is there stays as it is. **Modify
file** sends only what you changed: a size or a maximum you did not touch
is not part of the statement.

**Drop tablespace** offers to drop it even if it holds objects, to delete
its data files too, and to drop foreign keys of other tables that point
into it. Before it runs, TOra shows the statement and asks once more.

The settings of the Storage Manager under Preferences are labeled wrongly
in this version.
